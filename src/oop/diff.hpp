/*
 * What changed between two snapshots, holding by holding.
 *
 * For a position held as shares in both snapshots the dollar change splits
 * cleanly: market effect is the old share count repriced at the new price,
 * activity effect is whatever the change in share count is worth. Positions
 * that appear or disappear are all activity. Holdings known only by value
 * (cash, plan funds) cannot be split, so their change is unattributed.
 *
 * market_total + activity_total + unattributed_total always equals
 * new_total - old_total.
 *
 * A Rename says a symbol changed its ticker. The holding is then followed
 * across the change instead of showing as one removal and one addition, and
 * the Change records the symbol it used to have.
 */
#pragma once

#include "core/date.hpp"
#include "core/money.hpp"
#include "oop/portfolio.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace portfolio::oop {

enum class ChangeKind { Added, Removed, SharesChanged, PriceChanged, ValueChanged };

std::string_view to_string(ChangeKind kind);

struct Rename {
    std::string from;
    std::string to;
};

struct Change {
    std::string account;
    std::string symbol;
    std::string old_symbol;
    ChangeKind kind = ChangeKind::ValueChanged;
    Money old_value;
    Money new_value;
    Money market_effect;
    Money activity_effect;
    Money unattributed_effect;
    std::optional<Quantity> old_shares;
    std::optional<Quantity> new_shares;
    std::optional<Price> old_price;
    std::optional<Price> new_price;
};

struct PortfolioDiff {
    Date from;
    Date to;
    Money old_total;
    Money new_total;
    Money market_total;
    Money activity_total;
    Money unattributed_total;
    std::vector<Change> changes;
};

PortfolioDiff diff(const Portfolio& before, const Portfolio& after, const std::vector<Rename>& renames = {});

}
