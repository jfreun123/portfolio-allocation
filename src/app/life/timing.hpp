/*
 * When each decision starts and ends, and the path that follows from it.
 *
 * lay_out settles the ends, links each job to the next and fills in what depends
 * on the whole path: a partner's part, Social Security and the kids' milestones.
 * The Path points into the plan, which has to outlive it.
 *
 * settle_starts finds the age for every decision that starts once enough is
 * saved. Each is left out until the plan without it has the amount, earliest
 * first, so one can depend on another. One that never gets there before work
 * stops is left waiting and takes no part in the path.
 */
#pragma once

#include "app/life/walk.hpp"

namespace portfolio::app {

Savings savings_today(const Holdings& today, const Life& life);
bool starts_by_savings(const Decision& decision);
bool stops_work(const Decision& decision);
Path lay_out(Life& life);
void settle_starts(Life& life, Savings start);

}
