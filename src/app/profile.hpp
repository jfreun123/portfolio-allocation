/*
 * The date of birth, kept in profile.csv (item, value), and the age it gives.
 */
#pragma once

#include "core/date.hpp"

#include <expected>
#include <filesystem>
#include <optional>
#include <string>

namespace portfolio::app {

std::expected<std::optional<Date>, std::string> birth_date(const std::filesystem::path& data_dir);
std::expected<void, std::string> set_birth_date(const std::filesystem::path& data_dir, std::optional<Date> date);
int age_on(Date birth, Date day);

}
