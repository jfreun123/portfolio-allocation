/*
 * year_facts gives, for every calendar year the history covers from its first
 * day, what the yearly review (years.hpp) fills in: value at the close of the
 * year before and at the year's end or the latest snapshot, deposits by
 * account, and each broker's time-weighted return.
 */
#pragma once

#include "core/date.hpp"
#include "core/money.hpp"

#include <cstdint>
#include <expected>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace portfolio::app {

struct YearFacts {
    int year = 0;
    Date through;
    Money opening;
    Money closing;
    std::map<std::string, Money> deposits;
    std::map<std::string, std::int64_t> broker_return_bp;
};

std::expected<std::vector<YearFacts>, std::string> year_facts(const std::filesystem::path& data_dir);

}
