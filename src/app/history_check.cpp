#include "app/history_check.hpp"

#include "app/rebuild.hpp"
#include "core/lists.hpp"
#include "oop/loader.hpp"

#include <cstdint>
#include <format>
#include <limits>
#include <map>
#include <utility>

namespace portfolio::app {

namespace {

constexpr std::int64_t cash_tolerance_cents = 100;

std::int64_t units_dated(const Ledger& ledger, Date date, const Key& key) {
    std::int64_t units = 0;
    for (const Transaction& transaction : ledger.transactions) {
        if (transaction.date == date && transaction.account == key.first && transaction.symbol == key.second) {
            units += transaction.units;
        }
    }
    return units;
}

Money cash_dated(const Ledger& ledger, Date date, const std::string& account) {
    Money amount;
    for (const Transaction& transaction : ledger.transactions) {
        if (transaction.date == date && transaction.account == account) {
            amount = amount + transaction.amount;
        }
    }
    return amount;
}

}

Validation validate(const Ledger& ledger) {
    Validation validation;
    for (std::size_t i = 0; i + 1 < ledger.real.size(); ++i) {
        const Date snapshot = ledger.real_dates[i];
        const std::string date = format_date(snapshot);
        const Balances actual = balances_in(ledger, ledger.real[i]);
        const Balances rebuilt = balances_on(ledger, snapshot);

        for (const auto& [name, cash] : actual.cash) {
            const auto found = rebuilt.cash.find(name);
            if (found == rebuilt.cash.end() || !contains(ledger.covered_accounts, name) ||
                magnitude((cash - found->second).cents) <= cash_tolerance_cents) {
                continue;
            }
            const Money same_day = cash_dated(ledger, snapshot, name);
            if (same_day != Money{} &&
                magnitude((cash - (found->second - same_day)).cents) <= cash_tolerance_cents) {
                validation.late_postings.push_back(
                    std::format("{} cash: {} dated {} posted after that day's snapshot was taken", name,
                                plain_money(same_day), date));
                continue;
            }
            validation.mismatches.push_back(
                ShareMismatch{date, name, "CASH", plain_money(cash), plain_money(found->second)});
        }
        std::map<Key, std::pair<std::int64_t, std::int64_t>> both;
        for (const auto& [key, position] : actual.shares) {
            both[key].first = position.shares;
        }
        for (const auto& [key, position] : rebuilt.shares) {
            both[key].second = position.shares;
        }
        for (const auto& [key, counts] : both) {
            const bool is_comparable =
                contains(ledger.covered_accounts, key.first) && actual.fixed.find(key) == actual.fixed.end();
            if (!is_comparable || magnitude(counts.first - counts.second) <= share_tolerance) {
                continue;
            }
            const std::int64_t same_day = units_dated(ledger, snapshot, key);
            if (same_day != 0 && magnitude(counts.first - (counts.second - same_day)) <= share_tolerance) {
                validation.late_postings.push_back(
                    std::format("{} in {}: {} shares dated {} posted after that day's snapshot was taken",
                                key.second, key.first, plain_quantity(Quantity{same_day}), date));
                continue;
            }
            validation.mismatches.push_back(ShareMismatch{date, key.first, key.second,
                                                          plain_quantity(Quantity{counts.first}),
                                                          plain_quantity(Quantity{counts.second})});
        }
    }
    return validation;
}

std::expected<HistoryCheck, std::string> check_history(const std::filesystem::path& data_dir) {
    const auto ledger = read_ledger(data_dir);
    if (!ledger) {
        return std::unexpected(ledger.error());
    }
    Validation validation = validate(*ledger);
    HistoryCheck check{ledger->transactions.size(), ledger->real.size() - 1, std::move(validation.mismatches),
                       std::move(validation.late_postings), {}, {}};
    const auto weeks = oop::list_snapshots(data_dir, "estimates");
    if (!weeks) {
        return check;
    }
    for (Date week : *weeks) {
        const Balances state = balances_on(*ledger, week);
        for (const auto& [key, position] : state.shares) {
            if (magnitude(position.shares) <= share_tolerance ||
                ledger->real.back().find_account(key.first) == nullptr) {
                continue;
            }
            const std::string name = key.second + " in " + key.first;
            if (position.shares < 0) {
                add_once(check.left_out, name);
            } else if (!price_at(*ledger, key.second, week)) {
                const bool has_fallback =
                    nearest(ledger->implied, key.second, week, std::numeric_limits<int>::max()).has_value();
                add_once(has_fallback ? check.price_fallbacks : check.left_out, name);
            }
        }
    }
    return check;
}

}
