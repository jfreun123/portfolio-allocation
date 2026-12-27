/*
 * What the plan takes for granted, and what happens when it turns out worse or
 * better.
 *
 * A bet is something the plan needs but nobody controls: how work goes, family,
 * health, and what money does.
 *
 * Each bet changes one thing only, so any of them can happen together. The
 * plan is worked out again with each one alone, with all the ticked ones at
 * once, and with the ticked parts of Plan B on top of those: spending less
 * or more from the first of them on, housing aside, leaving less behind, and not
 * buying a home that is still ahead, for the rent the plan had before it or
 * plan_b_rent. Each of those is also tried alone. Decisions that start by savings move by
 * themselves.
 *
 * room is how many percent more, or less when negative, could be spent from the
 * first ticked bet on with retiring left where it is planned.
 *
 * story is what happens in the plan with the ticked bets, to put in words.
 *
 * as_ticked holds that plan with the ticked parts of Plan B too, not worked out
 * yet.
 *
 * given is the plan as it was read, before any amounts were filled in, and life
 * the same plan worked out.
 */
#pragma once

#include "app/life/walk.hpp"

namespace portfolio::app {

Risks risks(const Life& given, const Life& life, const Holdings& today);

}
