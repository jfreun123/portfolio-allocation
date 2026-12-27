/*
 * What something done now changes later.
 *
 * Each action is put into a copy of the plan on its own: spending less or more
 * every month for good or for some years, starting later, one purchase, a raise or a cut in the job
 * held now, a cut in every job, and a different share in the 401(k). Nothing ticked under bets is
 * counted.
 *
 * months is how much sooner work could stop, or later when negative, and empty
 * when it could not stop with or without it. saved is how much more there would
 * be when work is planned to stop, or at the last age when it never is, in
 * today's money.
 */
#pragma once

#include "app/life/walk.hpp"

namespace portfolio::app {

std::vector<Action> actions(const Life& given, const Life& life, const Holdings& today);

}
