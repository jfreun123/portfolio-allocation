/*
 * Reconciliation: every dollar of change that the market does not explain
 * must be explained by the owner. Each holding whose activity or
 * unattributed effect is non-zero becomes an item; explanations are matched
 * to items by account and symbol, and a snapshot is reconciled once every
 * item's explanations add up exactly to what it needs.
 *
 * Explanations for a snapshot live in reconciliations/YYYY-MM-DD.csv, named
 * for the later of the two snapshots being compared.
 */
#pragma once

#include "core/csv.hpp"
#include "core/date.hpp"
#include "core/money.hpp"
#include "oop/diff.hpp"

#include <cstddef>
#include <expected>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace portfolio::oop {

enum class Reason { Contribution, Withdrawal, Buy, Sell, Dividend, Interest, Fee, Transfer, Market, Other };

std::expected<Reason, std::string> parse_reason(std::string_view text);
std::string_view to_string(Reason reason);

struct Explanation {
    std::string account;
    std::string symbol;
    Reason reason = Reason::Other;
    Money amount;
    std::string note;
};

struct ReconcileItem {
    std::string account;
    std::string symbol;
    ChangeKind kind = ChangeKind::ValueChanged;
    Money needed;
    Money explained;

    Money remaining() const { return needed - explained; }
};

struct ReconcileReport {
    std::vector<ReconcileItem> items;
    std::vector<Explanation> unmatched;
    std::size_t open_items = 0;
    Money outstanding;

    bool reconciled() const { return open_items == 0 && unmatched.empty(); }
};

ReconcileReport reconcile(const PortfolioDiff& changes, const std::vector<Explanation>& explanations);

std::expected<std::vector<Explanation>, std::string> load_explanations(const CsvTable& table);
std::expected<std::vector<Explanation>, std::string> read_explanations(const std::filesystem::path& data_dir,
                                                                       Date snapshot);

}
