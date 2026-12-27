#include "app/tax.hpp"

#include "app/benefits.hpp"

#include <algorithm>
#include <cmath>
#include <span>

namespace portfolio::app {

namespace {

struct Bracket {
    double over = 0.0;
    double rate = 0.0;
};

struct Recapture {
    double over = 0.0;
    double base = 0.0;
    double added = 0.0;
    double income_over = 0.0;
};

struct Schedule {
    std::span<const Bracket> federal;
    std::span<const Bracket> state;
    std::span<const Bracket> city;
    std::span<const Recapture> recapture;
    double federal_deduction = 0.0;
    double state_deduction = 0.0;
    double medicare_over = 0.0;
};

constexpr Bracket federal_single[] = {{0, 0.10},       {12'400, 0.12},  {50'400, 0.22}, {105'700, 0.24},
                                      {201'775, 0.32}, {256'225, 0.35}, {640'600, 0.37}};
constexpr Bracket federal_joint[] = {{0, 0.10},       {24'800, 0.12},  {100'800, 0.22}, {211'400, 0.24},
                                     {403'550, 0.32}, {512'450, 0.35}, {768'700, 0.37}};
constexpr Bracket state_single[] = {{0, 0.039},         {8'500, 0.044},      {11'700, 0.0515},
                                    {13'900, 0.054},    {80'650, 0.059},     {215'400, 0.0685},
                                    {1'077'550, 0.0965}, {5'000'000, 0.103}, {25'000'000, 0.109}};
constexpr Bracket state_joint[] = {{0, 0.039},         {17'150, 0.044},     {23'600, 0.0515},
                                   {27'900, 0.054},    {161'550, 0.059},    {323'200, 0.0685},
                                   {2'155'350, 0.0965}, {5'000'000, 0.103}, {25'000'000, 0.109}};
constexpr Bracket city_single[] = {{0, 0.03078}, {12'000, 0.03762}, {25'000, 0.03819}, {50'000, 0.03876}};
constexpr Bracket city_joint[] = {{0, 0.03078}, {21'600, 0.03762}, {45'000, 0.03819}, {90'000, 0.03876}};
constexpr Recapture recapture_single[] = {{80'650, 0, 567, 107'650},
                                          {215'400, 567, 2'047, 215'400},
                                          {1'077'550, 2'614, 30'172, 1'077'550},
                                          {5'000'000, 32'786, 32'500, 5'000'000}};
constexpr Recapture recapture_joint[] = {{27'900, 0, 333, 107'650},
                                         {161'550, 333, 807, 161'550},
                                         {323'200, 1'140, 3'071, 323'200},
                                         {2'155'350, 4'211, 60'350, 2'155'350},
                                         {5'000'000, 64'561, 32'500, 5'000'000}};

constexpr Schedule single{federal_single, state_single, city_single, recapture_single, 16'100, 8'000, 200'000};
constexpr Schedule joint{federal_joint, state_joint, city_joint, recapture_joint, 32'200, 16'050, 250'000};

constexpr double local_tax_limit = 10'000;
constexpr double own_401k_limit = 24'500;
constexpr double matched_pay_limit = 360'000;
constexpr double family_leave_limit = 411.91;
constexpr double disability = 31.20;

double tax_on(double income, std::span<const Bracket> brackets) {
    double tax = 0.0;
    for (std::size_t i = 0; i < brackets.size() && income > brackets[i].over; ++i) {
        const double top = i + 1 < brackets.size() ? std::min(income, brackets[i + 1].over) : income;
        tax += (top - brackets[i].over) * brackets[i].rate;
    }
    return tax;
}

double recaptured(double income, double taxable, std::span<const Recapture> bands) {
    double tax = 0.0;
    for (const Recapture& band : bands) {
        if (taxable > band.over) {
            tax = band.base + band.added * std::clamp((income - band.income_over) / 50'000.0, 0.0, 1.0);
        }
    }
    return tax;
}

Money money(double dollars) {
    return Money{std::llround(dollars * 100.0)};
}

}

Paycheck paycheck(Money total, const PayRules& rules) {
    const Schedule& schedule = rules.is_married ? joint : single;
    const double pay = std::max(total.cents / 100.0, 0.0);
    const double state_taxable = std::max(pay - schedule.state_deduction, 0.0);

    Paycheck result;
    result.total = total;
    result.federal = money(tax_on(std::max(pay - schedule.federal_deduction, 0.0), schedule.federal));
    result.state = money(tax_on(state_taxable, schedule.state) + recaptured(pay, state_taxable, schedule.recapture));
    result.city = money(tax_on(state_taxable, schedule.city));
    result.payroll = money(std::min(pay, social_security_limit) * 0.062 + pay * 0.0145 +
                           std::max(pay - schedule.medicare_over, 0.0) * 0.009 +
                           std::min(pay * 0.00432, family_leave_limit) + std::min(pay * 0.005, disability));
    result.own_401k = money(std::min(pay * rules.own_rate, own_401k_limit));
    result.match = money(std::min(pay, matched_pay_limit) * rules.match_rate);
    result.take_home =
        total - result.federal - result.state - result.city - result.payroll - result.own_401k;
    return result;
}

Partner partner_adds(Money own, Money partner, const PayRules& rules) {
    PayRules married = rules;
    married.is_married = true;
    const Paycheck both = paycheck(own + partner, married);
    const Paycheck mine = paycheck(own, married);
    const Paycheck theirs = paycheck(partner, married);
    const auto extra_medicare = [](Money pay) { return std::max(pay.cents / 100.0 - joint.medicare_over, 0.0) * 0.009; };
    const Money payroll = mine.payroll + theirs.payroll +
                          money(extra_medicare(own + partner) - extra_medicare(own) - extra_medicare(partner));
    const Money left = own + partner - both.federal - both.state - both.city - payroll - mine.own_401k - theirs.own_401k;
    PayRules unmarried = rules;
    unmarried.is_married = false;
    const Money added = left - paycheck(own, rules).take_home;
    return {added, theirs.own_401k + theirs.match, added - paycheck(partner, unmarried).take_home};
}

Money tax_saved_by_interest(Money total, Money interest, double prices, const PayRules& rules) {
    if (interest <= Money{} || total <= Money{}) {
        return {};
    }
    const Schedule& schedule = rules.is_married ? joint : single;
    const Paycheck check = paycheck(total, rules);
    const double pay = total.cents / 100.0;
    const double local_tax = (check.state + check.city).cents / 100.0;
    const double listed = interest.cents / 100.0 + std::min(local_tax, local_tax_limit / prices);
    const double over_top = std::max(pay - schedule.federal.back().over, 0.0);
    const double deduction = listed - std::min(listed, over_top) * 2.0 / 37.0;
    const double tax = tax_on(std::max(pay - deduction, 0.0), schedule.federal);
    return std::max(check.federal - money(tax), Money{});
}

Money total_for(Money take_home, const PayRules& rules) {
    std::int64_t low = 0;
    std::int64_t high = std::max<std::int64_t>(take_home.cents, 0) * 4 + 100;
    while (high - low > 1) {
        const std::int64_t middle = low + (high - low) / 2;
        (paycheck(Money{middle}, rules).take_home < take_home ? low : high) = middle;
    }
    return take_home.cents <= 0 ? Money{} : Money{high};
}

}
