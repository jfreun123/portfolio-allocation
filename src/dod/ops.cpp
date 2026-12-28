#include "dod/ops.hpp"

namespace portfolio::dod {

namespace {

std::vector<Money> roll_up(const std::vector<Money>& by_category, const std::vector<std::uint16_t>& parent,
                           std::size_t parent_count) {
    std::vector<Money> totals(parent_count);
    for (std::size_t category = 0; category < by_category.size(); ++category) {
        if (parent[category] != Universe::none) {
            totals[parent[category]] += by_category[category];
        }
    }
    return totals;
}

void record(Diff& result, std::uint16_t account, std::uint32_t symbol, oop::ChangeKind kind, std::int64_t market,
            std::int64_t activity, std::int64_t unattributed) {
    result.account.push_back(account);
    result.symbol.push_back(symbol);
    result.kind.push_back(kind);
    result.market.push_back(market);
    result.activity.push_back(activity);
    result.unattributed.push_back(unattributed);
    result.market_total.cents += market;
    result.activity_total.cents += activity;
    result.unattributed_total.cents += unattributed;
}

void compare_rows(Diff& result, const Snapshot& before, std::size_t i, const Snapshot& after, std::size_t j) {
    const std::int64_t old_value = before.value[i];
    const std::int64_t new_value = after.value[j];

    if (before.by_shares[i] != 0 && after.by_shares[j] != 0) {
        const bool same_shares = before.shares[i] == after.shares[j];
        if (same_shares && before.price[i] == after.price[j]) {
            return;
        }
        const std::int64_t repriced = market_value(Quantity{before.shares[i]}, Price{after.price[j]}).cents;
        const oop::ChangeKind kind = same_shares ? oop::ChangeKind::PriceChanged : oop::ChangeKind::SharesChanged;
        record(result, after.account[j], after.symbol[j], kind, repriced - old_value, new_value - repriced, 0);
        return;
    }
    if (before.by_shares[i] == after.by_shares[j] && old_value == new_value) {
        return;
    }
    record(result, after.account[j], after.symbol[j], oop::ChangeKind::ValueChanged, 0, 0, new_value - old_value);
}

}

Money total_value(const Snapshot& snapshot) {
    std::int64_t total = 0;
    for (std::int64_t value : snapshot.value) {
        total += value;
    }
    return Money{total};
}

std::vector<Money> value_by_category(const Snapshot& snapshot, const Universe& universe) {
    std::vector<Money> totals(universe.category_names.size());
    for (std::size_t i = 0; i < snapshot.size(); ++i) {
        totals[snapshot.category[i]].cents += snapshot.value[i];
    }
    return totals;
}

std::vector<Money> value_by_account(const Snapshot& snapshot, const Universe& universe) {
    std::vector<Money> totals(universe.account_names.size());
    for (std::size_t i = 0; i < snapshot.size(); ++i) {
        totals[snapshot.account[i]].cents += snapshot.value[i];
    }
    return totals;
}

std::vector<Money> value_by_group(const std::vector<Money>& by_category, const Universe& universe) {
    return roll_up(by_category, universe.category_group, universe.group_names.size());
}

std::vector<Money> value_by_asset_class(const std::vector<Money>& by_category, const Universe& universe) {
    return roll_up(by_category, universe.category_class, universe.class_names.size());
}

std::array<Money, tax_type_count> value_by_tax_type(const std::vector<Money>& by_account, const Universe& universe) {
    std::array<Money, tax_type_count> totals{};
    for (std::size_t account = 0; account < by_account.size(); ++account) {
        const auto slot = static_cast<std::size_t>(std::to_underlying(universe.account_tax_type[account]));
        totals[slot] += by_account[account];
    }
    return totals;
}

Diff diff(const Snapshot& before, const Snapshot& after) {
    Diff result;
    result.old_total = total_value(before);
    result.new_total = total_value(after);

    std::size_t i = 0;
    std::size_t j = 0;
    while (i < before.size() && j < after.size()) {
        if (before.key[i] < after.key[j]) {
            record(result, before.account[i], before.symbol[i], oop::ChangeKind::Removed, 0, -before.value[i], 0);
            ++i;
        } else if (after.key[j] < before.key[i]) {
            record(result, after.account[j], after.symbol[j], oop::ChangeKind::Added, 0, after.value[j], 0);
            ++j;
        } else {
            compare_rows(result, before, i, after, j);
            ++i;
            ++j;
        }
    }
    for (; i < before.size(); ++i) {
        record(result, before.account[i], before.symbol[i], oop::ChangeKind::Removed, 0, -before.value[i], 0);
    }
    for (; j < after.size(); ++j) {
        record(result, after.account[j], after.symbol[j], oop::ChangeKind::Added, 0, after.value[j], 0);
    }
    return result;
}

}
