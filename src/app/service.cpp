#include "app/service.hpp"

#include "core/csv.hpp"
#include "import/positions.hpp"
#include "oop/import.hpp"
#include "oop/loader.hpp"

#include <format>
#include <fstream>
#include <system_error>
#include <utility>

namespace portfolio::app {

namespace {

constexpr std::string_view uncategorized = "Uncategorized";

std::string describe_numbers(const oop::Change& change) {
    if (change.kind == oop::ChangeKind::SharesChanged) {
        return std::format("{} -> {} shares", format_quantity(*change.old_shares),
                           format_quantity(*change.new_shares));
    }
    if (change.kind == oop::ChangeKind::PriceChanged) {
        return std::format("{} -> {}", format_price(*change.old_price), format_price(*change.new_price));
    }
    if (change.kind == oop::ChangeKind::Added && change.new_shares) {
        return std::format("{} shares", format_quantity(*change.new_shares));
    }
    if (change.kind == oop::ChangeKind::Removed && change.old_shares) {
        return std::format("{} shares", format_quantity(*change.old_shares));
    }
    return std::format("{} -> {}", format_money(change.old_value), format_money(change.new_value));
}

}

namespace {

using Fields = std::vector<std::pair<std::string_view, std::string>>;

bool has_value(const CsvTable& table, std::size_t column, std::string_view value) {
    for (const std::vector<std::string>& cells : table.rows) {
        if (cells[column] == value) {
            return true;
        }
    }
    return false;
}

bool contains(const std::vector<std::string>& values, std::string_view value) {
    for (const std::string& candidate : values) {
        if (candidate == value) {
            return true;
        }
    }
    return false;
}

std::expected<void, std::string> append_row(const std::filesystem::path& path, const CsvTable& table,
                                            const Fields& fields) {
    std::string line;
    for (std::size_t i = 0; i < table.header.size(); ++i) {
        if (i > 0) {
            line += ',';
        }
        for (const auto& [name, value] : fields) {
            if (name == table.header[i]) {
                line += csv_field(value);
            }
        }
    }
    const auto existing = read_text(path);
    if (!existing) {
        return std::unexpected(existing.error());
    }
    std::ofstream file{path, std::ios::app};
    if (!existing->empty() && existing->back() != '\n') {
        file << '\n';
    }
    file << line << '\n';
    file.close();
    if (!file) {
        return std::unexpected(std::format("cannot write {}", path.string()));
    }
    return {};
}

std::expected<void, std::string> add_what_is_new(const std::filesystem::path& data_dir,
                                                 const broker::Export& exported, ImportSummary& summary) {
    const std::filesystem::path accounts_path = data_dir / "accounts.csv";
    const auto accounts = read_csv(accounts_path);
    if (!accounts) {
        return std::unexpected(accounts.error());
    }
    const auto account_column = accounts->column("account");
    if (!account_column) {
        return std::unexpected("accounts: " + account_column.error());
    }
    for (const broker::Account& source : exported.accounts) {
        const std::string name = oop::resolve_account(*accounts, source.name);
        if (has_value(*accounts, *account_column, name) || contains(summary.added_accounts, name)) {
            continue;
        }
        const std::string& broker = source.broker.empty() ? exported.source : source.broker;
        const auto added =
            append_row(accounts_path, *accounts, {{"account", name}, {"broker", broker}, {"tax_type", "unknown"}});
        if (!added) {
            return std::unexpected(added.error());
        }
        summary.added_accounts.push_back(name);
    }

    const std::filesystem::path securities_path = data_dir / "securities.csv";
    if (!std::filesystem::exists(securities_path)) {
        std::ofstream file{securities_path};
        file << "symbol,category,note,formerly\n";
    }
    const auto securities = read_csv(securities_path);
    if (!securities) {
        return std::unexpected(securities.error());
    }
    const auto symbol_column = securities->column("symbol");
    if (!symbol_column) {
        return std::unexpected("securities: " + symbol_column.error());
    }
    for (const broker::Account& source : exported.accounts) {
        for (const broker::Position& position : source.positions) {
            const std::string symbol = position.is_cash ? "CASH" : position.symbol;
            if (has_value(*securities, *symbol_column, symbol) || contains(summary.added_securities, symbol)) {
                continue;
            }
            const auto added =
                append_row(securities_path, *securities, {{"symbol", symbol}, {"category", std::string{uncategorized}}});
            if (!added) {
                return std::unexpected(added.error());
            }
            summary.added_securities.push_back(symbol);
        }
    }
    if (summary.added_securities.empty()) {
        return {};
    }

    const std::filesystem::path categories_path = data_dir / "categories.csv";
    const auto categories = read_csv(categories_path);
    if (!categories) {
        return std::unexpected(categories.error());
    }
    const auto category_column = categories->column("category");
    if (!category_column) {
        return std::unexpected("categories: " + category_column.error());
    }
    if (!has_value(*categories, *category_column, uncategorized)) {
        return append_row(categories_path, *categories, {{"category", std::string{uncategorized}}});
    }
    return {};
}

}

std::optional<Date> previous_snapshot(const std::vector<Date>& dates, Date date) {
    std::optional<Date> previous;
    for (Date candidate : dates) {
        if (candidate < date) {
            previous = candidate;
        }
    }
    return previous;
}

std::expected<Comparison, std::string> compare(const std::filesystem::path& data_dir,
                                               const oop::CategoryScheme& scheme, Date from, Date to) {
    const auto before = oop::read_snapshot(data_dir, scheme, from);
    if (!before) {
        return std::unexpected(before.error());
    }
    const auto after = oop::read_snapshot(data_dir, scheme, to);
    if (!after) {
        return std::unexpected(after.error());
    }
    const auto reviews = oop::read_reviews(data_dir, to);
    if (!reviews) {
        return std::unexpected(reviews.error());
    }
    std::vector<oop::Rename> renames;
    if (std::filesystem::exists(data_dir / "securities.csv")) {
        const auto securities = oop::read_securities(data_dir);
        if (!securities) {
            return std::unexpected(securities.error());
        }
        renames = oop::renames_from(*securities);
    }
    Comparison comparison;
    comparison.changes = oop::diff(*before, *after, renames);
    comparison.report = oop::reconcile(comparison.changes, *reviews);
    return comparison;
}

std::expected<ImportSummary, std::string> import_file(const std::filesystem::path& data_dir,
                                                      const std::filesystem::path& export_path) {
    const auto text = read_text(export_path);
    if (!text) {
        return std::unexpected(text.error());
    }
    const auto exported = broker::parse_export(*text);
    if (!exported) {
        return std::unexpected(exported.error());
    }
    ImportSummary summary;
    const auto prepared = add_what_is_new(data_dir, *exported, summary);
    if (!prepared) {
        return std::unexpected(prepared.error());
    }
    const auto scheme = oop::read_categories(data_dir);
    if (!scheme) {
        return std::unexpected(scheme.error());
    }
    const auto dates = oop::list_snapshots(data_dir);
    if (!dates) {
        return std::unexpected(dates.error());
    }
    const auto accounts = read_csv(data_dir / "accounts.csv");
    if (!accounts) {
        return std::unexpected(accounts.error());
    }
    const auto securities = oop::read_securities(data_dir);
    if (!securities) {
        return std::unexpected(securities.error());
    }

    summary.source = exported->source;
    summary.account_count = exported->accounts.size();
    summary.as_of = exported->as_of;
    summary.written = data_dir / "snapshots" / (format_date(summary.as_of) + ".csv");
    summary.merged = std::filesystem::exists(summary.written);
    summary.base_date = summary.merged ? std::optional<Date>{summary.as_of} : previous_snapshot(*dates, summary.as_of);

    std::optional<oop::Portfolio> base;
    if (summary.base_date) {
        auto loaded = oop::read_snapshot(data_dir, *scheme, *summary.base_date);
        if (!loaded) {
            return std::unexpected(loaded.error());
        }
        base = std::move(*loaded);
    }

    auto outcome = oop::import_positions(*exported, *accounts, *securities, *scheme, base ? &*base : nullptr);
    if (!outcome) {
        return std::unexpected(outcome.error());
    }

    std::ofstream file{summary.written};
    file << oop::to_holdings_csv(outcome->portfolio);
    file.close();
    if (!file) {
        return std::unexpected(std::format("cannot write {}", summary.written.string()));
    }

    summary.total = outcome->portfolio.value();
    summary.carried_forward = std::move(outcome->carried_forward);
    summary.warnings = std::move(outcome->warnings);
    return summary;
}

std::expected<void, std::string> add_review(const std::filesystem::path& data_dir, Date snapshot,
                                            const oop::Review& review) {
    const std::filesystem::path directory = data_dir / "reconciliations";
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    if (error) {
        return std::unexpected(std::format("cannot create {}: {}", directory.string(), error.message()));
    }
    const std::filesystem::path path = directory / (format_date(snapshot) + ".csv");
    const bool is_new = !std::filesystem::exists(path);

    std::ofstream file{path, std::ios::app};
    if (is_new) {
        file << "account,symbol,event,note\n";
    }
    file << std::format("{},{},{},{}\n", csv_field(review.account), csv_field(review.symbol),
                        oop::to_string(review.event), csv_field(review.note));
    file.close();
    if (!file) {
        return std::unexpected(std::format("cannot write {}", path.string()));
    }
    return {};
}

std::string summarize(const oop::Change& change) {
    const std::string renamed = change.old_symbol.empty() ? "" : std::format(" (was {})", change.old_symbol);
    switch (change.kind) {
    case oop::ChangeKind::Added:
        if (change.new_shares) {
            return std::format("Bought {} shares, a new position", format_quantity(*change.new_shares));
        }
        return "New holding";
    case oop::ChangeKind::Removed:
        if (change.old_shares) {
            return std::format("Sold all {} shares", format_quantity(*change.old_shares));
        }
        return "Holding closed";
    case oop::ChangeKind::SharesChanged: {
        const std::int64_t before = change.old_shares->ten_thousandths;
        const std::int64_t after = change.new_shares->ten_thousandths;
        const Quantity moved{after > before ? after - before : before - after};
        const std::string_view direction = after > before ? "more" : "fewer";
        return std::format("{} {} shares: {} to {}{}", format_quantity(moved), direction,
                           format_quantity(*change.old_shares), format_quantity(*change.new_shares), renamed);
    }
    case oop::ChangeKind::PriceChanged:
        return describe_price(change) + renamed;
    case oop::ChangeKind::ValueChanged:
        return std::format("{} to {}", format_money(change.old_value), format_money(change.new_value));
    }
    return "";
}

std::string describe_price(const oop::Change& change) {
    if (!change.old_price || !change.new_price || !change.old_shares) {
        return "";
    }
    return std::format("{} to {} a share", format_price(*change.old_price), format_price(*change.new_price));
}

std::string describe(const oop::Change& change) {
    if (change.old_symbol.empty()) {
        return describe_numbers(change);
    }
    return std::format("was {}; {}", change.old_symbol, describe_numbers(change));
}

}
