#include "app/service.hpp"

#include "app/audit.hpp"

#include "core/csv.hpp"
#include "import/positions.hpp"
#include "oop/import.hpp"
#include "oop/loader.hpp"

#include <algorithm>
#include <ctime>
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

struct LatestRow {
    std::string account;
    std::string symbol;
    std::string category;
    std::string shares;
    std::string price;
};

std::vector<std::pair<std::string, std::string>> detect_renames(const broker::Export& exported,
                                                                const CsvTable& accounts,
                                                                const std::vector<LatestRow>& latest,
                                                                const std::vector<oop::SecurityInfo>& known) {
    std::vector<std::pair<std::string, std::string>> found;
    std::vector<std::pair<std::string, std::string>> rejected;
    for (const broker::Account& source : exported.accounts) {
        const std::string account = oop::resolve_account(accounts, source.name);
        for (const broker::Position& arrival : source.positions) {
            if (arrival.is_cash || !arrival.shares || !arrival.price ||
                oop::find_security(known, arrival.symbol) != nullptr) {
                continue;
            }
            bool seen_before = false;
            for (const LatestRow& row : latest) {
                seen_before = seen_before || row.symbol == arrival.symbol;
            }
            if (seen_before) {
                continue;
            }
            std::vector<std::string> candidates;
            for (const LatestRow& row : latest) {
                if (row.account != account || row.shares.empty() || row.price.empty()) {
                    continue;
                }
                bool still_held = false;
                for (const broker::Position& position : source.positions) {
                    const oop::SecurityInfo* security = oop::find_security(known, position.symbol);
                    still_held = still_held || position.symbol == row.symbol ||
                                 (security != nullptr && security->symbol == row.symbol);
                }
                const auto shares = parse_quantity(row.shares);
                const auto price = parse_price(row.price);
                if (still_held || !shares || !price || *shares != *arrival.shares || price->ten_thousandths <= 0) {
                    continue;
                }
                std::int64_t gap = arrival.price->ten_thousandths - price->ten_thousandths;
                if (gap < 0) {
                    gap = -gap;
                }
                const bool is_fractional = shares->ten_thousandths % 10'000 != 0;
                const bool is_close = gap * 100 <= price->ten_thousandths * 3;
                const bool is_plausible = gap * 100 <= price->ten_thousandths * 15;
                if (is_plausible && (is_fractional || is_close)) {
                    candidates.push_back(row.symbol);
                }
            }
            if (candidates.size() != 1) {
                continue;
            }
            const std::pair<std::string, std::string> rename{candidates[0], arrival.symbol};
            bool conflicts = false;
            for (const auto& [was, now] : found) {
                conflicts = conflicts || (was == rename.first) != (now == rename.second);
            }
            if (conflicts) {
                rejected.push_back(rename);
            } else if (std::find(found.begin(), found.end(), rename) == found.end()) {
                found.push_back(rename);
            }
        }
    }
    for (const auto& bad : rejected) {
        std::erase_if(found, [&](const auto& rename) { return rename.first == bad.first || rename.second == bad.second; });
    }
    return found;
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
    const auto known = oop::load_securities(*securities);
    if (!known) {
        return std::unexpected(known.error());
    }
    std::vector<std::pair<std::string, std::string>> earlier_labels;
    std::vector<LatestRow> latest_rows;
    const auto dates = oop::list_snapshots(data_dir);
    if (dates && !dates->empty()) {
        const auto latest = read_csv(data_dir / "snapshots" / (format_date(dates->back()) + ".csv"));
        if (latest) {
            const auto columns = latest->columns({"symbol", "category", "account", "shares", "price"});
            if (columns) {
                for (const std::vector<std::string>& cells : latest->rows) {
                    earlier_labels.emplace_back(cells[(*columns)[0]], cells[(*columns)[1]]);
                    latest_rows.push_back(LatestRow{cells[(*columns)[2]], cells[(*columns)[0]], cells[(*columns)[1]],
                                                    cells[(*columns)[3]], cells[(*columns)[4]]});
                }
            }
        }
    }
    std::vector<std::string> handled;
    for (const auto& [was, now] : detect_renames(exported, *accounts, latest_rows, *known)) {
        std::string label{uncategorized};
        const oop::SecurityInfo* previous = oop::find_security(*known, was);
        for (const LatestRow& row : latest_rows) {
            if (row.symbol == was && !row.category.empty()) {
                label = row.category;
            }
        }
        if (previous != nullptr && !previous->category.empty()) {
            label = previous->category;
        }
        CsvTable with_formerly = *securities;
        if (!with_formerly.column("formerly")) {
            with_formerly.header.push_back("formerly");
            for (std::vector<std::string>& cells : with_formerly.rows) {
                cells.push_back("");
            }
            const auto widened = write_csv(securities_path, with_formerly);
            if (!widened) {
                return std::unexpected(widened.error());
            }
        }
        const auto added =
            append_row(securities_path, with_formerly, {{"symbol", now}, {"category", label}, {"formerly", was}});
        if (!added) {
            return std::unexpected(added.error());
        }
        handled.push_back(now);
        summary.renamed.push_back(std::format("{} is now {}", was, now));
    }
    for (const broker::Account& source : exported.accounts) {
        for (const broker::Position& position : source.positions) {
            const std::string symbol = position.is_cash ? "CASH" : position.symbol;
            if (oop::find_security(*known, symbol) != nullptr || contains(handled, symbol)) {
                continue;
            }
            handled.push_back(symbol);
            std::string label{uncategorized};
            for (const auto& [earlier_symbol, earlier_label] : earlier_labels) {
                if (earlier_symbol == symbol && !earlier_label.empty()) {
                    label = earlier_label;
                }
            }
            const auto added = append_row(securities_path, *securities, {{"symbol", symbol}, {"category", label}});
            if (!added) {
                return std::unexpected(added.error());
            }
            if (label == uncategorized) {
                summary.added_securities.push_back(symbol);
            }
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

EventTotals event_totals(const Comparison& comparison) {
    EventTotals totals;
    totals.price = comparison.changes.market_total;
    for (const oop::ReviewItem& item : comparison.report.items) {
        const Money moved = item.total.activity_effect + item.total.unattributed_effect;
        switch (item.event) {
        case oop::Event::Bought:
            totals.bought += moved;
            break;
        case oop::Event::Sold:
            totals.sold += moved;
            break;
        case oop::Event::ReinvestedDividend:
            totals.dividends += moved;
            break;
        case oop::Event::PriceChange:
            totals.price += moved;
            break;
        case oop::Event::CashMoved:
            totals.cash += moved;
            break;
        case oop::Event::Other:
            totals.other += moved;
            break;
        }
    }
    return totals;
}

std::expected<std::filesystem::path, std::string> backup(const std::filesystem::path& data_dir,
                                                         const std::filesystem::path& destination,
                                                         std::string_view label) {
    const std::time_t now = std::time(nullptr);
    std::tm local{};
    localtime_r(&now, &local);
    char stamp[32] = {};
    std::strftime(stamp, sizeof stamp, "%Y-%m-%d-%H%M%S", &local);
    const std::string name = std::string{stamp} + "-" + std::string{label};
    const std::filesystem::path target = destination / name;

    std::error_code error;
    std::filesystem::create_directories(target, error);
    if (error) {
        return std::unexpected(std::format("cannot create {}: {}", target.string(), error.message()));
    }
    const auto options =
        std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing;
    for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator{data_dir, error}) {
        const std::string name = entry.path().filename().string();
        const bool is_data_file = entry.is_regular_file() && entry.path().extension() == ".csv";
        const bool is_data_folder =
            entry.is_directory() && (name == "snapshots" || name == "reconciliations" || name == "sources" || name == "history");
        if (is_data_file || is_data_folder) {
            std::filesystem::copy(entry.path(), target / name, options, error);
            if (error) {
                return std::unexpected(std::format("cannot copy {}: {}", entry.path().string(), error.message()));
            }
        }
    }

    std::vector<std::filesystem::path> existing;
    for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator{destination, error}) {
        if (entry.is_directory()) {
            existing.push_back(entry.path());
        }
    }
    std::sort(existing.begin(), existing.end());
    for (std::size_t i = 0; i + backups_to_keep < existing.size(); ++i) {
        std::filesystem::remove_all(existing[i], error);
    }
    return target;
}

std::expected<void, std::string> set_category(const std::filesystem::path& data_dir, const std::string& symbol,
                                              const std::string& category) {
    if (symbol.empty() || category.empty()) {
        return std::unexpected("a symbol and a label are both required");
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
    if (!has_value(*categories, *category_column, category)) {
        const auto added = append_row(categories_path, *categories, {{"category", category}});
        if (!added) {
            return std::unexpected(added.error());
        }
    }

    const std::filesystem::path securities_path = data_dir / "securities.csv";
    if (!std::filesystem::exists(securities_path)) {
        std::ofstream file{securities_path};
        file << "symbol,category,note,formerly\n";
    }
    auto securities = read_csv(securities_path);
    if (!securities) {
        return std::unexpected(securities.error());
    }
    const auto columns = securities->columns({"symbol", "category"});
    if (!columns) {
        return std::unexpected("securities: " + columns.error());
    }
    for (std::vector<std::string>& cells : securities->rows) {
        if (cells[(*columns)[0]] == symbol) {
            cells[(*columns)[1]] = category;
            return write_csv(securities_path, *securities);
        }
    }
    return append_row(securities_path, *securities, {{"symbol", symbol}, {"category", category}});
}

std::expected<void, std::string> set_tax_type(const std::filesystem::path& data_dir, const std::string& account,
                                              TaxType tax_type) {
    const std::filesystem::path path = data_dir / "accounts.csv";
    auto accounts = read_csv(path);
    if (!accounts) {
        return std::unexpected(accounts.error());
    }
    const auto columns = accounts->columns({"account", "tax_type"});
    if (!columns) {
        return std::unexpected("accounts: " + columns.error());
    }
    for (std::vector<std::string>& cells : accounts->rows) {
        if (cells[(*columns)[0]] == account) {
            cells[(*columns)[1]] = std::string{to_string(tax_type)};
            return write_csv(path, *accounts);
        }
    }
    return std::unexpected(std::format("there is no account named '{}'", account));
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
                                               const oop::CategoryScheme& scheme, Date from, Date to,
                                               bool with_reviews) {
    const auto before = oop::read_snapshot(data_dir, scheme, from);
    if (!before) {
        return std::unexpected(before.error());
    }
    const auto after = oop::read_snapshot(data_dir, scheme, to);
    if (!after) {
        return std::unexpected(after.error());
    }
    auto reviews = oop::read_reviews(data_dir, to);
    if (!reviews) {
        return std::unexpected(reviews.error());
    }
    if (!with_reviews) {
        reviews->clear();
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

Comparison compare_loaded(const oop::Portfolio& before, const oop::Portfolio& after,
                          const std::vector<oop::Rename>& renames, const std::vector<oop::Review>& reviews) {
    Comparison comparison;
    comparison.changes = oop::diff(before, after, renames);
    comparison.report = oop::reconcile(comparison.changes, reviews);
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
    const auto saved = backup(data_dir, data_dir / "backups", "before-import");
    if (!saved) {
        return std::unexpected(saved.error());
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

    const std::vector<SourceRow> base_rows =
        summary.base_date ? read_sources(data_dir, *summary.base_date) : std::vector<SourceRow>{};
    std::vector<SourceRow> rows;
    for (const oop::Account& account : outcome->portfolio.accounts()) {
        if (account.holdings().empty()) {
            continue;
        }
        const broker::Account* imported = nullptr;
        for (const broker::Account& source : exported->accounts) {
            if (oop::resolve_account(*accounts, source.name) == account.name()) {
                imported = &source;
            }
        }
        if (imported != nullptr) {
            rows.push_back(SourceRow{account.name(), exported->source, imported->reported_total,
                                     format_date(summary.as_of)});
            continue;
        }
        SourceRow carried{account.name(), "unknown", std::nullopt,
                          summary.base_date ? format_date(*summary.base_date) : ""};
        for (const SourceRow& row : base_rows) {
            if (row.account == account.name()) {
                carried = row;
            }
        }
        rows.push_back(carried);
    }
    const auto recorded = write_sources(data_dir, summary.as_of, rows);
    if (!recorded) {
        return std::unexpected(recorded.error());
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
