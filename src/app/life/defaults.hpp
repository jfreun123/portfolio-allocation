/*
 * Works out every amount nobody typed.
 *
 * fill_base covers life as it is now. fill_decisions goes through the decisions
 * in the order they start, so each one builds on what the ones before it left:
 * a second new job starts from the first, and a budget for kids from the one
 * for two. Kids who come before a wedding get the budget for two already, so the
 * order never makes a family cheaper. Anything typed, or that life.csv gives a default for, is kept.
 */
#pragma once

#include "app/life/path.hpp"

namespace portfolio::app {

void fill_base(Life& life, const Holdings& today);
void fill_decisions(Life& life, int current_age);

}
