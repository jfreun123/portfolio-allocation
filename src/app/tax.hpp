/*
 * What is left of a year's pay in New York City, by the 2026 rules.
 *
 * Covers federal, state and city income tax, with the city's 14% surcharge and the standard deduction, the
 * state's recapture of its lower brackets, Social Security, Medicare, state
 * disability and paid family leave. Leaves out credits, itemized deductions but for a mortgage,
 * pension payments and anything else taken from pay before tax. The 401(k) is
 * Roth: it is paid from income that has been taxed.
 *
 * All pay is taxed alike. A bonus has more withheld when it is paid, which is
 * settled when taxes are filed, so only the total matters here. Just above the
 * top state brackets the recapture takes more than all of an extra dollar, so
 * total_for is only exact below about $1 million.
 */
#pragma once

#include "core/money.hpp"

namespace portfolio::app {

struct PayRules {
    bool is_married = false;
    double own_rate = 0.06;
    double match_rate = 0.06;
};

struct Paycheck {
    Money total;
    Money federal;
    Money state;
    Money city;
    Money payroll;
    Money own_401k;
    Money match;
    Money take_home;
};

Paycheck paycheck(Money total, const PayRules& rules);
/*
 * What marrying adds to a household on top of the first person's paycheck(own,
 * rules): the partner's pay, less the change in tax from filing one joint
 * return. tax_saved is the part of take_home beyond what the partner would
 * keep filing alone, and is below zero when filing together costs more. Payroll taxes and 401(k) limits still count for each person.
 */
struct Partner {
    Money take_home;
    Money saved;
    Money tax_saved;
};

Partner partner_adds(Money own, Money partner, const PayRules& rules);
/*
 * How much less federal tax a household earning total pays when it lists its
 * mortgage interest and state and city income tax in place of the standard
 * deduction, or zero when that is no better. Everything is in today's money.
 * prices is how much they have risen, since the most that counts of the state
 * and city tax does not rise with them. That is the $10,000 it is from 2030 on,
 * and up to about $40,000 before then. Lowering state and city tax this way is
 * left out, as is property tax, which only matters when the $10,000 is not used
 * up already. Above the top bracket each dollar saves 35 cents, not 37.
 */
Money tax_saved_by_interest(Money total, Money interest, double prices, const PayRules& rules);
Money total_for(Money take_home, const PayRules& rules);

}
