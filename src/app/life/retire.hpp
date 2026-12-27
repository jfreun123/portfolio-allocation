/*
 * Finds the first age a decision that sets pay, such as retiring, could start
 * with the money lasting. It tries each age in turn between the jobs before and
 * after it, with everything else on the path where it is. crash is the percent
 * lost that year, in hundredths, or 0 for none.
 */
#pragma once

#include "app/life/walk.hpp"

#include <cstddef>

namespace portfolio::app {

std::int64_t wanted_at_end(const Path& path);
bool lasts(const Path& path, Savings start);
std::optional<int> earliest_age(Path path, std::size_t index, Savings start, std::int64_t crash);

}
