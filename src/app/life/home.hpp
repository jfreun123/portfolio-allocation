/*
 * A home bought by a decision, year by year: what it is worth, what is owed and
 * what was paid when it was bought. All in the money of the year it falls in.
 *
 * upfront is the part of the price paid at once, after any help, in every year
 * and not only the first.
 */
#pragma once

#include "app/life.hpp"

namespace portfolio::app {

struct Mortgage {
    double borrowed = 0.0;
    double monthly_rate = 0.0;

    double payment() const;
    double owed(int years) const;
};

struct Home {
    double worth = 0.0;
    double owed = 0.0;
    double repaid = 0.0;
    double upfront = 0.0;
};

Home home_after(const Decision& decision, int bought_in, int since, double raise);

}
