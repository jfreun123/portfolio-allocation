/*
 * distributions lists what each holding paid between two dates: the cash
 * amount, and the units it bought back when it was reinvested.
 */
#pragma once

#include "core/date.hpp"
#include "core/money.hpp"

#include <cstdint>
#include <expected>
#include <filesystem>
#include <string>
#include <vector>

namespace portfolio::app {

struct Distribution {
    std::string account;
    std::string symbol;
    Money amount;
    std::int64_t reinvested_ten_thousandths = 0;
};

std::expected<std::vector<Distribution>, std::string> distributions(const std::filesystem::path& data_dir, Date from, Date to);

}
