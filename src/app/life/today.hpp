/*
 * Where a plan starts: what is held now, taken from the latest snapshot, and
 * the age that goes with the date of birth.
 *
 * contributed is what went into retirement accounts over the last year. It
 * stays at zero until the history covers about a year.
 */
#pragma once

#include "app/life/life.hpp"
#include "core/date.hpp"

#include <expected>
#include <filesystem>

namespace portfolio::app {

struct Today {
    Holdings holdings;
    std::optional<Date> birth;
    std::optional<int> age;
};

std::expected<Today, std::string> read_today(const std::filesystem::path& data_dir);

}
