/*
 * What something done now changes later.
 *
 * Each action is put into a copy of the plan on its own: spending less or more
 * every month for good or for some years, starting later, one purchase, a raise in every
 * job or for some years, a cut in the job held now or in every one, and a different share in the 401(k). Nothing ticked under bets is
 * counted.
 *
 * A raise in every job ends where the plan moves to a job that pays less than the
 * one before it, such as teaching, as that is a choice about something other than
 * pay. until names that job. A raise for some years covers every job in them, and
 * pay then goes back to what is planned.
 *
 * months is how much sooner work could stop, or later when negative, and empty
 * when it could not stop with or without it. saved is how much more there would
 * be when work is planned to stop, or at the last age when it never is, in
 * today's money.
 *
 * months_sooner is the same for any amount more kept each year until an age, and
 * any amount more right away.
 */
#pragma once

#include "app/life/walk.hpp"

namespace portfolio::app {

struct Extra {
    Money yearly;
    std::optional<int> until;
    Money once;
};

std::optional<int> months_sooner(const Life& given, const Extra& extra, const Holdings& today);
std::vector<Action> actions(const Life& given, const Life& life, const Holdings& today);

}
