/*
 * A second working-out of a plan, to catch mistakes in the first.
 *
 * recheck takes the decisions and amounts life() settled on and works the
 * whole path out again, year by year, without using any of the code in
 * life.cpp. It asks "which decision decides this cost this year?" where life()
 * applies every change in turn, and pays a mortgage down month by month where
 * life() uses a formula. Taxes come from tax.hpp in both, so they are only
 * checked by its own tests.
 *
 * The answer is the first age where pay, housing, costs, savings or home differ
 * by more than a dollar, or empty when the two agree on every year.
 */
#pragma once

#include "app/life.hpp"

#include <optional>

namespace portfolio::app {

std::optional<int> recheck(const Life& life, const LifeStep& step, const Holdings& today, bool has_crash);

}
