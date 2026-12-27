#include "app/life/teaching.hpp"

#include "app/life/items.hpp"
#include "app/life/templates.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace portfolio::app {

namespace {

constexpr std::array yearly_steps = {80'166.0, 81'584.0, 82'184.0, 83'247.0, 84'164.0, 87'355.0, 92'569.0, 102'262.5,
                                     104'967.0, 104'967.0, 109'604.0, 109'604.0, 109'604.0, 112'761.0, 112'761.0, 119'425.0,
                                     119'425.0, 119'425.0, 121'176.0, 121'176.0, 134'106.0, 134'106.0, 141'384.0};

constexpr double paid_into_pension = 0.06;
constexpr int years_to_earn_one = 5;
constexpr int years_averaged = 3;
constexpr int years_for_more = 20;
constexpr int years_for_early = 30;
constexpr int early_pension_age = 58;
constexpr int pension_age = 63;
constexpr int years_before_raises = 5;
constexpr double raised_part = 1'800'000.0;

double share_of_final_pay(int years) {
    return years < years_for_more ? years / 60.0 : 0.35 + 0.02 * (years - years_for_more);
}

}

bool is_teaching(const Decision& decision) {
    return decision.kind == kinds::teacher && decision.is_job;
}

PayRules job_rules(const Decision& decision, PayRules rules) {
    if (decision.kind == kinds::teacher) {
        rules.own_rate = paid_into_pension;
        rules.match_rate = 0.0;
    }
    return rules;
}

double steps_up(const Decision& decision, int years_in) {
    if (!is_teaching(decision) || effect(decision, "pay_steps") == 0) {
        return 1.0;
    }
    const auto step = std::min(static_cast<std::size_t>(std::max(years_in, 0)), yearly_steps.size() - 1);
    return yearly_steps[step] / yearly_steps.front();
}

Money total_after(const Decision& decision, int years_in) {
    if (!decision.pay) {
        return {};
    }
    const Money first = decision.pay->check.total;
    return Money{std::llround(static_cast<double>(first.cents) * steps_up(decision, decision.years_before + years_in))};
}

double take_home_added(const Decision& decision, int years_in, const PayRules& rules) {
    const Money total = total_after(decision, years_in);
    if (!decision.pay || total == decision.pay->check.total) {
        return 0.0;
    }
    const PayRules own = job_rules(decision, rules);
    return static_cast<double>((paycheck(total, own).take_home - paycheck(decision.pay->check.total, own).take_home).cents);
}

std::optional<Pension> pension_of(const Decision& decision, const Path& path) {
    const LifeValue* typed = find_value(decision.effects, "pension");
    const std::optional<int> end = path.end(decision);
    if (!is_teaching(decision) || typed == nullptr || !end) {
        return std::nullopt;
    }
    const int start = path.start(decision);
    const int years = decision.years_before + *end - start;
    const bool is_early = years >= years_for_early && *end >= early_pension_age;
    const int from = is_early ? *end : std::max(*end, pension_age);
    if (typed->is_typed) {
        return Pension{from, static_cast<double>(typed->value)};
    }
    if (years < years_to_earn_one) {
        return std::nullopt;
    }
    const double raise = rate_of(path.base, "raise");
    double final_pay = 0.0;
    for (int age = *end - years_averaged; age < *end; ++age) {
        final_pay += static_cast<double>(total_after(decision, age - start).cents) * grown(raise, age - from) / years_averaged;
    }
    return Pension{from, std::round(final_pay * share_of_final_pay(years))};
}

double pension_at(const Pension& pension, int age, double raise) {
    if (age < pension.from) {
        return 0.0;
    }
    double paid = pension.yearly;
    for (int year = years_before_raises; year <= age - pension.from; ++year) {
        const double part = std::min(paid, raised_part);
        paid += part * std::clamp(raise / 2.0, 0.01, 0.03);
    }
    return paid / grown(raise, age - pension.from);
}

Money pension_after_tax(Money pension, Money household, const PayRules& rules) {
    return pension - (paycheck(household + pension, rules).federal - paycheck(household, rules).federal);
}

void fill_pension(Decision& decision, const Path& path) {
    if (is_teaching(decision) && has_item(decision, "pension") && decision.is_on) {
        const std::optional<Pension> pension = pension_of(decision, path);
        const LifeValue* typed = find_value(decision.effects, "pension");
        decision.pension_from = pension ? std::optional{pension->from} : std::nullopt;
        if (!typed->is_typed) {
            put_fallback(decision.effects, "pension", pension ? std::llround(pension->yearly) : 0);
        }
    }
}

}
