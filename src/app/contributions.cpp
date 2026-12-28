#include "app/contributions.hpp"

#include "app/transactions.hpp"
#include "oop/loader.hpp"

#include <algorithm>

namespace portfolio::app {

namespace {

std::chrono::year_month month_of(Date date) {
    return {date.year(), date.month()};
}

std::vector<MoneyMove> moves_in_held_accounts(const std::vector<MoneyMove>& moves, const oop::Portfolio& portfolio) {
    std::vector<MoneyMove> kept;
    for (const MoneyMove& move : moves) {
        const oop::Account* account = portfolio.find_account(move.account);
        if (account != nullptr && !account->holdings().empty()) {
            kept.push_back(move);
        }
    }
    return kept;
}

Contributions by_month(const std::vector<MoneyMove>& moves, const oop::Portfolio& portfolio) {
    Contributions found;
    if (moves.empty()) {
        return found;
    }
    const auto [first, last] = std::ranges::minmax(moves, {}, &MoneyMove::date);
    for (std::chrono::year_month month = month_of(first.date); month <= month_of(last.date); month += std::chrono::months{1}) {
        found.months.push_back(month);
    }
    const std::vector<Money> none(found.months.size());
    found.income = none;
    for (const oop::Account& account : portfolio.accounts()) {
        const bool has_deposits = std::ranges::any_of(moves, [&](const MoneyMove& move) {
            return move.kind == MoveKind::Deposit && move.account == account.name();
        });
        if (has_deposits) {
            found.accounts.push_back({account.name(), none});
        }
    }
    for (const MoneyMove& move : moves) {
        const auto slot = static_cast<std::size_t>((month_of(move.date) - found.months.front()).count());
        if (move.kind == MoveKind::Income) {
            found.income[slot] += move.amount;
        } else {
            std::ranges::find(found.accounts, move.account, &AccountDeposits::account)->deposits[slot] += move.amount;
        }
    }
    return found;
}

}

std::expected<Contributions, std::string> contributions(const std::filesystem::path& data_dir) {
    if (!has_history(data_dir)) {
        return Contributions{};
    }
    const auto money = money_history(data_dir);
    if (!money) {
        return std::unexpected(money.error());
    }
    const auto scheme = oop::read_categories(data_dir);
    const auto dates = oop::list_snapshots(data_dir);
    if (!scheme || !dates || dates->empty()) {
        return std::unexpected("there is no snapshot to match the transaction history to");
    }
    const auto latest = oop::read_snapshot(data_dir, *scheme, dates->back());
    if (!latest) {
        return std::unexpected(latest.error());
    }
    return by_month(moves_in_held_accounts(money->moves, *latest), *latest);
}

}
