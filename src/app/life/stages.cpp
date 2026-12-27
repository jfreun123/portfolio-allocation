#include "app/life/stages.hpp"

#include <algorithm>
#include <cstdlib>

namespace portfolio::app {

namespace {

constexpr double most_drift = 0.03;
constexpr double least_drift_cents = 100.0;

bool is_near(Money a, Money b) {
    const auto larger = static_cast<double>(std::max(std::abs(a.cents), std::abs(b.cents)));
    const auto moved = static_cast<double>(std::abs(a.cents - b.cents));
    return moved <= std::max(larger * most_drift, least_drift_cents);
}

bool is_same_line(const BudgetLine& a, const BudgetLine& b) {
    return a.item == b.item && a.source == b.source && is_near(a.amount, b.amount);
}

bool are_same_lines(const std::vector<BudgetLine>& a, const std::vector<BudgetLine>& b) {
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), is_same_line);
}

}

bool is_same_stage(const LifeYear& before, const LifeYear& after) {
    return is_near(before.contributed_today, after.contributed_today) && are_same_lines(before.income, after.income) &&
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
