/*
 * A home bought by a decision, year by year: what it is worth, what is owed and
 * what was paid when it was bought. All in the money of the year it falls in.
 *
 * interest is what can be deducted of the interest paid that year: all of it up
 * to deductible_debt owed, and a smaller share of it over that. The limit does
 * not rise with prices.
 *
 * upfront is the part of the price paid at once, after any help, in every year
 * and not only the first. It is below zero when the help is more than the price,
 * and the rest is yours to keep.
 *
 * left_from_sale is what selling it leaves, after agents and transfer taxes, the
 * rest of the mortgage, and tax on the gain. The part of the gain nobody taxes
 * is a fixed amount that does not rise with prices, so most of a home kept for
 * decades is taxed. The rate is a rough one for federal, state and city.
 */
#pragma once

#include "app/life/life.hpp"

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
    double interest = 0.0;
};

Home home_after(const Decision& decision, int bought_in, int since, double raise);
double left_from_sale(const Home& home, double paid, bool is_married);

}
