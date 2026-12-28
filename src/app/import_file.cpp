#include "app/import_file.hpp"

#include "app/backup.hpp"
#include "app/comparison.hpp"
#include "app/sources.hpp"
#include "core/csv.hpp"
#include "core/lists.hpp"
#include "import/parse_export.hpp"
#include "oop/import.hpp"
#include "oop/loader.hpp"

#include <algorithm>
#include <cstdint>
#include <format>
#include <fstream>
#include <string_view>
#include <utility>

namespace portfolio::app {

namespace {

constexpr std::string_view uncategorized = "Uncategorized";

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

    const auto base_rows = summary.base_date ? read_sources(data_dir, *summary.base_date) : std::vector<SourceRow>{};
    if (!base_rows) {
        return std::unexpected(base_rows.error());
    }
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
        for (const SourceRow& row : *base_rows) {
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

}
