/*
 * Finds plans that do not make sense, in plain words for the person to read.
 *
 * fill_warnings fills in warning for each decision that is on and cannot do what it
 * says: it ends before it starts, its pay or growth is replaced the whole time
 * by a later decision, it brings pay back after retiring, it is a second home,
 * or it is Social Security before the age it can start. It also fills in
 * shortfall, the years of work in which more is spent than earned.
 *
 * Nothing here changes the numbers.
 */
#pragma once

#include "app/life/life.hpp"

namespace portfolio::app {

inline constexpr int social_security_age = 62;

void fill_warnings(Life& life);

}
