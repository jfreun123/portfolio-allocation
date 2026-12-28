/*
 * What each holding earned between two dates.
 *
 * A gain is the value at the end, less the value at the start, less the money that
 * went in. base is the money that was in: the starting value plus each amount put
 * in, counted for the part of the period it was there. What an account earned that no
 * holding explains is the gain of its cash.
 *
 * without_holdings is the same total worked out without looking at any holding
 * (change in value less deposits), for the audit to hold the rest to.
 */
#pragma once

#include "app/ledger.hpp"
#include "oop/portfolio.hpp"

#include <map>

namespace portfolio::app {

struct GainCell {
    double gain = 0.0;
    double base = 0.0;
};

struct Earnings {
    std::map<Key, GainCell> holdings;
    Money without_holdings;
};

Earnings earned_between(const Ledger& ledger, const oop::Portfolio& start, const oop::Portfolio& finish, Date from, Date to);

}
