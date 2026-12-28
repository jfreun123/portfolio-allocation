/*
 * What was put into each account each month, and what the holdings paid out.
 *
 * Only accounts that still hold something count. months runs from the first move
 * to the last with none left out, and every list has one entry per month. It is
 * empty when no transactions have been fetched.
 */
#pragma once

#include "core/money.hpp"

#include <chrono>
#include <expected>
#include <filesystem>
#include <string>
#include <vector>

namespace portfolio::app {

struct AccountDeposits {
    std::string account;
    std::vector<Money> deposits;
};

struct Contributions {
    std::vector<std::chrono::year_month> months;
    std::vector<AccountDeposits> accounts;
    std::vector<Money> income;
};

std::expected<Contributions, std::string> contributions(const std::filesystem::path& data_dir);

}
