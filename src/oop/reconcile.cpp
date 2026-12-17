#include "oop/reconcile.hpp"

#include <array>
#include <format>
#include <utility>

namespace portfolio::oop {

namespace {

constexpr std::array<std::pair<Reason, std::string_view>, 10> reason_names{{
    {Reason::Contribution, "contribution"},
    {Reason::Withdrawal, "withdrawal"},
    {Reason::Buy, "buy"},
    {Reason::Sell, "sell"},
    {Reason::Dividend, "dividend"},
    {Reason::Interest, "interest"},
    {Reason::Fee, "fee"},
    {Reason::Transfer, "transfer"},
    {Reason::Market, "market"},
    {Reason::Other, "other"},
}};

ReconcileItem* find_item(std::vector<ReconcileItem>& items, const Explanation& explanation) {
    for (ReconcileItem& item : items) {
        if (item.account == explanation.account && item.symbol == explanation.symbol) {
            return &item;
        }
    }
    return nullptr;
}

}

std::expected<Reason, std::string> parse_reason(std::string_view text) {
    for (const auto& [reason, name] : reason_names) {
        if (name == text) {
            return reason;
        }
    }
    return std::unexpected(std::format("'{}' is not a reason", text));
}

std::string_view to_string(Reason reason) {
    for (const auto& [candidate, name] : reason_names) {
        if (candidate == reason) {
            return name;
        }
    }
    return "other";
}

ReconcileReport reconcile(const PortfolioDiff& changes, const std::vector<Explanation>& explanations) {
    ReconcileReport report;
    for (const Change& change : changes.changes) {
        const Money needed = change.activity_effect + change.unattributed_effect;
        if (needed != Money{}) {
            report.items.push_back(ReconcileItem{change.account, change.symbol, change.kind, needed, Money{}});
        }
    }

    for (const Explanation& explanation : explanations) {
        ReconcileItem* item = find_item(report.items, explanation);
        if (item == nullptr) {
            report.unmatched.push_back(explanation);
        } else {
            item->explained += explanation.amount;
        }
    }

    for (const ReconcileItem& item : report.items) {
        const Money remaining = item.remaining();
        if (remaining == Money{}) {
            continue;
        }
        ++report.open_items;
        report.outstanding += remaining < Money{} ? Money{} - remaining : remaining;
    }
    return report;
}

std::expected<std::vector<Explanation>, std::string> load_explanations(const CsvTable& table) {
    const auto columns = table.columns({"account", "symbol", "reason", "amount", "note"});
    if (!columns) {
        return std::unexpected("reconciliation: " + columns.error());
    }
    const std::vector<std::size_t>& c = *columns;

    std::vector<Explanation> explanations;
    for (std::size_t row = 0; row < table.rows.size(); ++row) {
        const std::vector<std::string>& cells = table.rows[row];
        const auto reason = parse_reason(cells[c[2]]);
        if (!reason) {
            return std::unexpected(std::format("reconciliation line {}: {}", row + 2, reason.error()));
        }
        const auto amount = parse_money(cells[c[3]]);
        if (!amount) {
            return std::unexpected(std::format("reconciliation line {}: {}", row + 2, amount.error()));
        }
        explanations.push_back(Explanation{cells[c[0]], cells[c[1]], *reason, *amount, cells[c[4]]});
    }
    return explanations;
}

std::expected<std::vector<Explanation>, std::string> read_explanations(const std::filesystem::path& data_dir,
                                                                       Date snapshot) {
    const std::filesystem::path path = data_dir / "reconciliations" / (format_date(snapshot) + ".csv");
    if (!std::filesystem::exists(path)) {
        return std::vector<Explanation>{};
    }
    const auto table = read_csv(path);
    if (!table) {
        return std::unexpected(table.error());
    }
    return load_explanations(*table);
}

}
