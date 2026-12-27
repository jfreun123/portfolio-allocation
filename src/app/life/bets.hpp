/*
 * What the plan takes for granted, each gone wrong on its own.
 *
 * A bet is something the plan needs but nobody controls: a better job coming
 * along, lasting, or existing at all, how investments grow, and what a partner
 * earns. For each, the plan is worked out again with that one thing gone wrong,
 * and once more with Plan B on top: spending less from then on, housing aside,
 * and leaving less behind. Decisions that start by savings move by themselves.
 *
 * given is the plan as it was read, before any amounts were filled in, and life
 * the same plan worked out.
 */
#pragma once

#include "app/life/walk.hpp"

namespace portfolio::app {

std::vector<Setback> setbacks(const Life& given, const Life& life, const Holdings& today);

}
