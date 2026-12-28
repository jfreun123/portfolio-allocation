/*
 * Broker-neutral shape of a positions export: accounts, each with positions
 * and, where the broker supplies one, the account total it reported. Each
 * broker's reader produces this.
 */
#pragma once

#include "core/date.hpp"
#include "core/money.hpp"

#include <optional>
#include <string>
#include <vector>

namespace portfolio::broker {

struct Position {
    std::string symbol;
    std::string description;
    bool is_cash = false;
    std::optional<Quantity> shares;
    std::optional<Price> price;
    Money market_value;
    std::optional<Money> cost_basis;
};

struct Account {
    std::string name;
    std::string broker;
    std::vector<Position> positions;
    std::optional<Money> reported_total;
};

struct Export {
    std::string source;
    Date as_of;
    std::vector<Account> accounts;
};

}
