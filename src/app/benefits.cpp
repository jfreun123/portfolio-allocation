#include "app/benefits.hpp"

#include <algorithm>
#include <cmath>
#include <functional>

namespace portfolio::app {

namespace {

constexpr std::size_t years_counted = 35;
constexpr double first_bend = 1'286;
constexpr double second_bend = 7'749;
constexpr int full_age = 67;

}

Money yearly_benefit(std::vector<Money> yearly_pay) {
    std::sort(yearly_pay.begin(), yearly_pay.end(), std::greater<>{});
    yearly_pay.resize(years_counted);
    double total = 0.0;
    for (const Money pay : yearly_pay) {
        total += std::clamp(pay.cents / 100.0, 0.0, social_security_limit);
    }
    const double average = total / (years_counted * 12);
    const double monthly = 0.90 * std::min(average, first_bend) +
                           0.32 * std::clamp(average - first_bend, 0.0, second_bend - first_bend) +
                           0.15 * std::max(average - second_bend, 0.0);
    return Money{std::llround(monthly * 1'200.0)};
}

double claim_factor(int age) {
    const int claimed = std::clamp(age, 62, 70);
    if (claimed >= full_age) {
        return 1.0 + 0.08 * (claimed - full_age);
    }
    const int months = (full_age - claimed) * 12;
    return 1.0 - std::min(months, 36) * 5.0 / 900.0 - std::max(months - 36, 0) * 5.0 / 1'200.0;
}

}
