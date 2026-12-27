#include "app/life/stages.hpp"

#include <algorithm>
#include <cstdlib>

namespace portfolio::app {

namespace {

constexpr double most_drift = 0.03;
constexpr double least_drift_cents = 100.0;
constexpr double most_income_drift = 0.01;

bool is_near(Money a, Money b, double least = least_drift_cents) {
    const auto larger = static_cast<double>(std::max(std::abs(a.cents), std::abs(b.cents)));
    const auto moved = static_cast<double>(std::abs(a.cents - b.cents));
    return moved <= std::max(larger * most_drift, least);
}

bool are_same_lines(const std::vector<BudgetLine>& a, const std::vector<BudgetLine>& b, double least = least_drift_cents) {
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [&](const BudgetLine& before, const BudgetLine& after) {
        return before.item == after.item && before.source == after.source && is_near(before.amount, after.amount, least);
    });
}

}

bool is_same_stage(const LifeYear& before, const LifeYear& after) {
    const double least_income = std::max(static_cast<double>(before.pay_today.cents) * most_income_drift, least_drift_cents);
    return is_near(before.contributed_today, after.contributed_today) && are_same_lines(before.income, after.income, least_income) &&
           are_same_lines(before.budget, after.budget);
}

std::vector<Stage> split_stages(const std::vector<LifeYear>& years) {
    std::vector<Stage> stages;
    const LifeYear* before = nullptr;
    for (const LifeYear& year : years) {
        if (before != nullptr && is_same_stage(*before, year)) {
            stages.back().last_age = year.age;
        } else {
            stages.push_back(Stage{.first_age = year.age,
                                   .last_age = year.age,
                                   .own_pay = year.pay_today - year.partner_today,
                                   .partner_pay = year.partner_today,
                                   .contributed = year.contributed_today,
                                   .budget = year.budget,
                                   .income = year.income});
        }
        before = &year;
    }
    return stages;
}

}
