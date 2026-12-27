/*
 * Finds the first age a decision that sets pay, such as retiring, could start
 * with the money lasting to long_life, or end_age if that is later. It tries
 * each age in turn between the jobs before and after it. Every try lays the
 * plan out again, so an answer is what the plan would show with that age
 * typed: costs and benefits that depend on when work stops move with it.
 *
 * passes is what an age has to pass, which is lasts unless told otherwise.
 *
 * months_to_stop is the same age in months. It takes what is missing when
 * stopping a year sooner, and what is spare at that age, and assumes the way
 * between them is even. What is spare is the least money there is after stopping, as a home
 * cannot be spent, or what is left at the end beyond what is wanted if that is less. When something other than money rules out the year
 * before, it is the age itself. It is for comparing small changes with each other.
 *
 * last_stop is the decision that ends work for good.
 */
#pragma once

#include "app/life/walk.hpp"

#include <cstddef>
#include <functional>

namespace portfolio::app {

std::int64_t wanted_at_end(const Path& path);
bool lasts(const Path& path, Savings start);
using Passes = std::function<bool(const Path&, Savings, int age)>;

bool money_lasts(const Path& path, Savings start, int age);
std::optional<int> earliest_age(Life life, std::size_t index, Savings start, const Passes& passes = money_lasts);
std::optional<double> months_to_stop(Life life, std::size_t index, Savings start);
std::optional<std::size_t> last_stop(const Life& life);

}
