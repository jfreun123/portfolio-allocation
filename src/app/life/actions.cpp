#include "app/life/actions.hpp"

#include "app/life/defaults.hpp"
#include "app/life/items.hpp"
#include "app/life/retire.hpp"
#include "app/life/timing.hpp"

#include <algorithm>
#include <cmath>
#include <future>

namespace portfolio::app {

namespace {

struct Result {
    std::optional<double> months;
    Money saved;
};

Result work_out(Life life, const Holdings& today, int saved_by) {
    fill_base(life, today);
    const Savings start = savings_today(today, life);
    settle_starts(life, start);
    const Path path = lay_out(life);
    Result result;
    for (const LifeYear& year : walk_with_benefits(path, start).years) {
        if (year.age <= saved_by) {
            result.saved = year.net_worth_today;
        }
    }
    if (const std::optional<std::size_t> stop = last_stop(life)) {
        result.months = months_to_stop(std::move(life), *stop, start);
    }
    return result;
}

Life with_event(Life plan, int age, const std::string& item, std::int64_t value, std::optional<int> until = std::nullopt) {
    Decision action{.name = "An action", .kind = "An action", .is_on = true, .from_age = age, .is_from_age_typed = true};
    action.until_age = until;
    put_typed(action.effects, item, value);
    plan.decisions.push_back(std::move(action));
    return plan;
}

Life with_base(Life plan, const std::string& item, std::int64_t value) {
    put_typed(plan.base, item, value);
    return plan;
}

constexpr std::int64_t least_pay = 100'000;

Life with_total(Life plan, std::int64_t total) {
    std::erase_if(plan.base, [](const LifeValue& value) { return value.item == "pay" && value.is_typed; });
    return with_base(std::move(plan), "comp", std::max(total, least_pay));
}

Life with_less_in_every_job(Life plan, const Life& life, std::int64_t less) {
    for (std::size_t i = 0; i < life.decisions.size(); ++i) {
        const Decision& job = life.decisions[i];
        if (!job.is_on || !job.is_job || !job.pay || effect(job, "set:pay") <= 0) {
            continue;
        }
        std::vector<LifeValue>& effects = plan.decisions[i].effects;
        for (LifeValue& value : effects) {
            value.is_typed = value.is_typed && value.item != "set:pay";
        }
        put_typed(effects, "comp", std::max(job.pay->check.total.cents - less, least_pay));
    }
    return with_total(std::move(plan), life.pay.check.total.cents - less);
}

}

std::vector<Action> actions(const Life& given, const Life& life, const Holdings& today) {
    const Amounts base = amounts_from(life.base);
    const auto amount = [&](const char* item) { return std::llround(amount_of(base, item)); };
    const int now = *life.current_age;
    const std::optional<std::size_t> stop = last_stop(life);
    const int saved_by = std::min(stop ? start_age(life.decisions[*stop], now) : oldest_age, static_cast<int>(amount("end_age")));
    const std::int64_t less = amount("act_spend_less");
    const int later = std::min(now + static_cast<int>(amount("act_wait_years")), oldest_age);

    const auto for_a_while = [&](const char* years, std::int64_t yearly) {
        return with_event(given, now, "add:pay", yearly, now + static_cast<int>(amount(years)));
    };

    std::vector<std::pair<std::string, Life>> plans;
    plans.emplace_back("act_spend_less", with_event(given, now, "add:pay", less));
    plans.emplace_back("act_less_years", for_a_while("act_less_years", amount("act_less_for_years")));
    plans.emplace_back("act_wait_years", with_event(given, later, "add:pay", less));
    plans.emplace_back("act_spend_more", with_event(given, now, "add:pay", -amount("act_spend_more")));
    plans.emplace_back("act_more_years", for_a_while("act_more_years", -amount("act_more_for_years")));
    plans.emplace_back("act_buy", with_event(given, now, "one_off", -amount("act_buy")));
    plans.emplace_back("act_raise", with_total(given, life.pay.check.total.cents + amount("act_raise")));
    plans.emplace_back("act_earn_less", with_total(given, life.pay.check.total.cents - amount("act_earn_less")));
    plans.emplace_back("act_earn_less_always", with_less_in_every_job(given, life, amount("act_earn_less_always")));
    plans.emplace_back("act_401k", with_base(given, "own_401k", amount("act_401k")));

    std::future<Result> planned = std::async(std::launch::async, work_out, given, today, saved_by);
    std::vector<std::future<Result>> changed;
    for (auto& [item, plan] : plans) {
        changed.push_back(std::async(std::launch::async, work_out, std::move(plan), today, saved_by));
    }
    const Result before = planned.get();
    std::vector<Action> found;
    for (std::size_t i = 0; i < plans.size(); ++i) {
        const Result after = changed[i].get();
        Action action{.item = plans[i].first, .saved = after.saved - before.saved, .could_stop = before.months.has_value(), .can_stop = after.months.has_value()};
        if (before.months && after.months) {
            action.months = static_cast<int>(std::llround(*before.months - *after.months));
        }
        found.push_back(std::move(action));
    }
    return found;
}

}
