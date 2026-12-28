/*
 * A plan worked out from start to end.
 *
 * life reads the plan in life.csv, and life_of takes its rows from anywhere. Both
 * run the same steps in order. Each step is a component of its own that can be
 * used and tested alone:
 *   items             what a row may hold, its unit and its range
 *   file              life.csv on disk, and a plan from its rows
 *   templates         the kinds of decision
 *   defaults          every amount nobody typed
 *   path              the decisions that are on, and who is active when
 *   social_security, kids, home, teaching
 *                     one kind of cost or income each
 *   timing            when each decision starts and ends
 *   walk              lives a path out year by year
 *   stages            years with the same budget, grouped
 *   retire            the first age work could stop
 *   bets              the plan again with one thing gone wrong
 *   actions           the plan again with one thing done now
 *   replay            the plan again through real markets
 *   checks            decisions that make no sense
 *   recheck           the whole path again, worked out a second way
 */
#pragma once

#include "app/life/life.hpp"
#include "core/csv.hpp"

#include <expected>
#include <filesystem>
#include <optional>
#include <string>

namespace portfolio::app {

std::expected<Life, std::string> life_of(const CsvTable& table, const Holdings& today, std::optional<int> age_from_birth);
std::expected<Life, std::string> life(const std::filesystem::path& data_dir, const Holdings& today,
                                      std::optional<int> age_from_birth);

}
