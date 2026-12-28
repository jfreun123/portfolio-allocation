/*
 * What teaching in New York City pays beyond the first year: raises with
 * experience, and the pension.
 *
 * Pay follows the union's schedule from September 2026 for a master's degree,
 * scaled to whatever the decision pays at first. A year that starts on one step
 * and ends on the next takes the middle of the two.
 *
 * The pension is Tier 6: a sixtieth of final pay for each year under 20, or 35%
 * for 20 years and 2% for each one after. Final pay is the average of the last
 * three years, in the money of those years. It takes five years to earn one. It
 * is paid from 63, or from the last day of work for anyone who leaves at 58 or
 * later with 30 years. Leaving sooner means waiting until 63 while prices rise.
 *
 * Once five years have been paid it goes up each year by half of inflation, at
 * least 1% and at most 3%, but only on its first $18,000. Everything here is in
 * today's money, so the pension shrinks. The federal government taxes it and
 * New York doesn't. The 6% teachers pay in comes out of take-home pay.
 *
 * years_before are years already taught when a decision carries on from another.
 *
 * held is when the job starts and ends, and raise is yearly inflation.
 */
#pragma once

#include "app/life/life.hpp"

#include <optional>

namespace portfolio::app {

struct YearsHeld {
    int start = 0;
    std::optional<int> end;
};

struct Pension {
    int from = 0;
    double yearly = 0.0;
};

bool is_teaching(const Decision& decision);
PayRules job_rules(const Decision& decision, PayRules rules);
double steps_up(const Decision& decision, int years_in);
Money total_after(const Decision& decision, int years_in);
double take_home_added(const Decision& decision, int years_in, const PayRules& rules);
std::optional<Pension> pension_of(const Decision& decision, YearsHeld held, double raise);
double pension_at(const Pension& pension, int age, double raise);
Money pension_after_tax(Money pension, Money household, const PayRules& rules);
void fill_pension(Decision& decision, YearsHeld held, double raise);

}
