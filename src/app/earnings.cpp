#include "app/earnings.hpp"

#include "core/lists.hpp"

#include <chrono>
#include <memory>
#include <string>

namespace portfolio::app {

namespace {

struct PositionGain {
    std::string account;
    std::string symbol;
    Money start;
    Money end;
    double net_in = 0.0;
    double weighted_in = 0.0;
};

bool moves_shares(const Transaction& transaction) {
    return transaction.type == "BUY" || transaction.type == "SELL" || transaction.type == "EXCHANGEIN" ||
           transaction.type == "EXCHANGEOUT" || is_deposit(transaction);
}

double money_into_position(const Transaction& transaction) {
    const double amount = static_cast<double>(magnitude(transaction.amount.cents));
    if (transaction.units != 0) {
        if (!moves_shares(transaction)) {
            return 0.0;
        }
        return transaction.units > 0 ? amount : -amount;
    }
    if (is_deposit(transaction) || transaction.type == "REALIZEDGAINLOSS") {
        return 0.0;
    }
    return -static_cast<double>(transaction.amount.cents);
}

void add_values(std::map<Key, PositionGain>& positions, const Ledger& ledger, const oop::Portfolio& portfolio,
                bool is_start) {
    for (const oop::Account& account : portfolio.accounts()) {
        for (const std::unique_ptr<oop::Holding>& holding : account.holdings()) {
            const std::string symbol = current_symbol(ledger.securities, holding->symbol());
            PositionGain& position = positions[{account.name(), symbol}];
            position.account = account.name();
            position.symbol = symbol;
            if (is_start) {
                position.start += holding->value();
            } else {
                position.end += holding->value();
            }
        }
    }
}

}

Earnings earned_between(const Ledger& ledger, const oop::Portfolio& start, const oop::Portfolio& finish, Date from,
                        Date to) {
    const oop::Portfolio& latest = ledger.real.back();
    Earnings earnings;
    std::map<Key, PositionGain> positions;
    add_values(positions, ledger, start, true);
    add_values(positions, ledger, finish, false);
    for (const auto& [key, position] : positions) {
        if (latest.find_account(position.account) != nullptr) {
            earnings.without_holdings = earnings.without_holdings + position.end - position.start;
        }
    }

    const double span = static_cast<double>((std::chrono::sys_days(to) - std::chrono::sys_days(from)).count());
    std::map<std::string, GainCell> account_flows;
    for (const Transaction& transaction : ledger.transactions) {
        if (!(from < transaction.date) || to < transaction.date) {
            continue;
        }
        const double weight = span > 0 ? (std::chrono::sys_days(to) - std::chrono::sys_days(transaction.date)).count() / span : 0.0;
        if (is_deposit(transaction)) {
            GainCell& flow = account_flows[transaction.account];
            flow.gain += transaction.amount.cents;
            flow.base += transaction.amount.cents * weight;
            if (latest.find_account(transaction.account) != nullptr) {
                earnings.without_holdings = earnings.without_holdings - transaction.amount;
            }
        }
        if (transaction.symbol.empty()) {
            continue;
        }
        const Key key{transaction.account, transaction.symbol};
        auto found = positions.find(key);
        if (found == positions.end() && transaction.units == 0) {
            continue;
        }
        if (found == positions.end()) {
            found = positions.emplace(key, PositionGain{transaction.account, transaction.symbol, {}, {}}).first;
        }
        const double into = money_into_position(transaction);
        found->second.net_in += into;
        found->second.weighted_in += into * weight;
    }

    for (const auto& [key, position] : positions) {
        if (latest.find_account(position.account) == nullptr) {
            continue;
        }
        GainCell& rest = earnings.holdings[{position.account, "CASH"}];
        if (position.symbol == "CASH") {
            rest.gain += position.end.cents - position.start.cents;
            rest.base += position.start.cents;
            continue;
        }
        rest.gain += position.net_in;
        rest.base -= position.weighted_in;
        GainCell& cell = earnings.holdings[key];
        cell.gain += position.end.cents - position.start.cents - position.net_in;
        cell.base += position.start.cents + position.weighted_in;
    }
    for (const auto& [account, flow] : account_flows) {
        const auto rest = earnings.holdings.find({account, "CASH"});
        if (rest != earnings.holdings.end()) {
            rest->second.gain -= flow.gain;
            rest->second.base += flow.base;
        }
    }
    return earnings;
}

}
