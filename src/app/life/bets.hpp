/*
 * What the plan takes for granted, and what happens when it goes wrong.
 *
 * A bet is something the plan needs but nobody controls: a better job coming
 * along, when, and for how long, keeping today's job, getting married, what a
 * partner earns, when kids come, and how investments grow.
 *
 * Each bet changes one thing only, so any of them can go wrong together. The
 * plan is worked out again with each one alone, with all the ticked ones at
 * once, and with the ticked parts of Plan B on top of those: spending less
 * from the first of them on, housing aside, leaving less behind, and not
 * buying a home that is still ahead. Decisions that start by savings move by
 * themselves.
 *
 * given is the plan as it was read, before any amounts were filled in, and life
 * the same plan worked out.
 */
#pragma once

#include "app/life/walk.hpp"

namespace portfolio::app {

Risks risks(const Life& given, const Life& life, const Holdings& today);

}
