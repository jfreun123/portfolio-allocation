/*
 * Finds the first age a decision that sets pay, such as retiring, could start
 * with the money lasting to long_life, or end_age if that is later. It tries
 * each age in turn between the jobs before and after it. Every try lays the
 * plan out again, so an answer is what the plan would show with that age
 * typed: costs and benefits that depend on when work stops move with it. crash
 * is the percent lost that year, in hundredths, or 0 for none.
 */
#pragma once

#include "app/life/walk.hpp"

#include <cstddef>

namespace portfolio::app {

std::int64_t wanted_at_end(const Path& path);
bool lasts(const Path& path, Savings start);
std::optional<int> earliest_age(Life life, std::size_t index, Savings start, std::int64_t crash);

}
