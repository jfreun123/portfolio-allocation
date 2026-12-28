/*
 * Everything the brokers say happened, from history/transactions.csv:
 *   date, account, symbol, type, units, amount
 * Units and amounts keep the signs the source reports, except that a sale always
 * takes units away and a purchase always adds them.
 *
 * money_history reads the same transactions for what the owner paid in and
 * what the holdings paid out: deposits and withdrawals (contributions,
 * withdrawals and transfers, so a move between two tracked accounts nets to
 * nothing) and income (dividends, interest and capital-gain distributions,
 * reinvested or not). With those exact, the change in value over any period
 * splits into money put in, income received, and the remainder, which is
 * price movement net of fees.
 */
#pragma once

#include "core/date.hpp"
#include "core/money.hpp"

#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace portfolio::app {

struct Transaction {
    Date date;
    std::string account;
    std::string symbol;
    std::string type;
    std::int64_t units = 0;
    Money amount;
};

enum class MoveKind { Deposit, Income };

struct MoneyMove {
    Date date;
    std::string account;
    MoveKind kind = MoveKind::Deposit;
    Money amount;
};

struct MoneyHistory {
    std::optional<Date> first;
    std::vector<MoneyMove> moves;
};

bool is_deposit(const Transaction& transaction);
bool is_income(const Transaction& transaction);
bool has_history(const std::filesystem::path& data_dir);
std::expected<std::vector<Transaction>, std::string> read_transactions(const std::filesystem::path& data_dir);
std::expected<MoneyHistory, std::string> money_history(const std::filesystem::path& data_dir);

}
