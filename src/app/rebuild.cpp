#include "app/rebuild.hpp"

#include "core/lists.hpp"
#include "oop/loader.hpp"

#include <algorithm>
#include <format>
#include <limits>
#include <memory>
#include <optional>

namespace portfolio::app {

Balances balances_in(const Ledger& ledger, const oop::Portfolio& portfolio) {
    Balances state;
    for (const std::string& name : ledger.cash_accounts) {
        if (portfolio.find_account(name) != nullptr) {
            state.cash[name] = Money{};
        }
    }
    for (const oop::Account& account : portfolio.accounts()) {
        for (const std::unique_ptr<oop::Holding>& holding : account.holdings()) {
            if (holding->shares()) {
                HeldShares& position =
                    state.shares[{account.name(), current_symbol(ledger.securities, holding->symbol())}];
                position.name = holding->name();
                position.shares += holding->shares()->ten_thousandths;
            } else if (holding->symbol() == "CASH") {
                state.cash[account.name()] = holding->value();
            } else {
                state.fixed[{account.name(), holding->symbol()}] = holding->value();
            }
        }
    }
    return state;
}

Balances balances_on(const Ledger& ledger, Date target) {
    Balances state = balances_in(ledger, ledger.real.back());
    for (const Transaction& transaction : ledger.transactions) {
        if (!(target < transaction.date) || ledger.real_dates.back() < transaction.date) {
            continue;
        }
        if (!transaction.symbol.empty() && transaction.units != 0) {
            state.shares[{transaction.account, transaction.symbol}].shares -= transaction.units;
        }
        const auto cash = state.cash.find(transaction.account);
        if (cash != state.cash.end()) {
            cash->second = cash->second - transaction.amount;
        }
    }
    return state;
}

std::expected<oop::Portfolio, std::string> rebuild_on(const Ledger& ledger, Date target, std::vector<std::string>& notes) {
    CsvTable no_holdings;
    no_holdings.header = {"account", "symbol", "name", "category", "shares", "price", "value", "note"};
    auto portfolio = oop::load_portfolio(ledger.accounts, no_holdings, ledger.scheme, target);
    if (!portfolio) {
        return std::unexpected(portfolio.error());
    }
    const Balances state = balances_on(ledger, target);

    for (const auto& [key, position] : state.shares) {
        oop::Account* account = portfolio->find_account(key.first);
        if (account == nullptr || magnitude(position.shares) <= share_tolerance) {
            continue;
        }
        if (position.shares < 0) {
            add_once(notes, std::format("{} in {} rebuilds to a negative share count in some weeks, so transactions "
                                        "are missing; it is left out of those weeks",
                                        key.second, key.first));
            continue;
        }
        std::optional<Price> price = price_at(ledger, key.second, target);
        if (!price) {
            price = nearest(ledger.implied, key.second, target, std::numeric_limits<int>::max());
            if (price) {
                add_once(notes, std::format("{} has no price near some weeks; it is held at the price of your "
                                            "nearest transaction in it",
                                            key.second));
            }
        }
        if (!price) {
            add_once(notes, std::format("{} has no price available, so it is left out", key.second));
            continue;
        }
        if (ledger.published.find(key.second) == ledger.published.end()) {
            add_once(notes, std::format("{} is not publicly priced (typical of a retirement-plan fund); it is priced "
                                        "from what your own transactions in it cost",
                                        key.second));
        }
        account->add(std::make_unique<oop::SharePosition>(key.second, name_of(ledger, key.second, position.name),
                                                          category_of(ledger, key.second), "",
                                                          Quantity{position.shares}, *price));
    }
    for (const auto& [name, cash] : state.cash) {
        oop::Account* account = portfolio->find_account(name);
        if (account == nullptr || cash == Money{}) {
            continue;
        }
        if (cash < Money{}) {
            add_once(notes, std::format("{} cash rebuilds to a negative balance in some weeks, so its cash history "
                                        "is incomplete; it is shown as zero in those weeks",
                                        name));
            continue;
        }
        account->add(std::make_unique<oop::ValueHolding>("CASH", "Cash", category_of(ledger, "CASH"), "", cash));
    }
    for (const auto& [key, value] : state.fixed) {
        oop::Account* account = portfolio->find_account(key.first);
        if (account != nullptr) {
            account->add(std::make_unique<oop::ValueHolding>(key.second, name_of(ledger, key.second, key.second),
                                                             category_of(ledger, key.second), "", value));
        }
    }
    return portfolio;
}

std::expected<oop::Portfolio, std::string> held_on(const Ledger& ledger, Date date) {
    if (std::ranges::find(ledger.real_dates, date) != ledger.real_dates.end()) {
        return oop::read_snapshot(ledger.data_dir, ledger.scheme, date);
    }
    std::vector<std::string> notes;
    return rebuild_on(ledger, date, notes);
}

std::expected<oop::Portfolio, std::string> portfolio_on(const std::filesystem::path& data_dir, Date date) {
    const auto ledger = read_ledger(data_dir);
    return ledger ? held_on(*ledger, date) : std::unexpected(ledger.error());
}

}
