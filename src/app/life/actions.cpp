#include "app/life/actions.hpp"

#include "app/life/defaults.hpp"
#include "app/life/items.hpp"
#include "app/life/retire.hpp"
#include "app/life/teaching.hpp"
#include "app/life/templates.hpp"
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

bool is_paid_job(const Decision& decision) {
    return decision.is_on && !decision.is_waiting && decision.is_job && decision.pay && effect(decision, "set:pay") > 0;
}

std::vector<std::size_t> paid_jobs(const Life& life) {
    std::vector<std::size_t> jobs;
    for (std::size_t i = 0; i < life.decisions.size(); ++i) {
        if (is_paid_job(life.decisions[i])) {
            jobs.push_back(i);
        }
    }
    std::stable_sort(jobs.begin(), jobs.end(), [&](std::size_t a, std::size_t b) {
        return start_age(life.decisions[a], *life.current_age) < start_age(life.decisions[b], *life.current_age);
    });
    return jobs;
}

Life with_more_in_jobs(Life plan, const Life& life, std::int64_t more, int until) {
    for (const std::size_t i : paid_jobs(life)) {
        const Decision& job = life.decisions[i];
        if (start_age(job, *life.current_age) >= until) {
            continue;
        }
        std::vector<LifeValue>& effects = plan.decisions[i].effects;
        for (LifeValue& value : effects) {
            value.is_typed = value.is_typed && value.item != "set:pay";
        }
        put_typed(effects, "comp", std::max(job.pay->check.total.cents + more, least_pay));
    }
    return with_total(std::move(plan), life.pay.check.total.cents + more);
}

const Decision* first_lower_paid(const Life& life) {
    Money before = life.pay.check.total;
    for (const std::size_t i : paid_jobs(life)) {
        const Money total = life.decisions[i].pay->check.total;
        if (total < before) {
            return &life.decisions[i];
        }
        before = total;
    }
    return nullptr;
}

void carry_on(Decision& job, const Decision& held, int years) {
    job.kind = held.kind;
    job.years_before = held.years_before + years;
    for (const LifeValue& change : held.effects) {
        const bool is_pay = change.item == "pay_steps" || (change.item == "pension" && change.is_typed);
        if (is_pay || change.item.starts_with(set_prefix) || change.item.starts_with(add_prefix)) {
            job.effects.push_back(change);
        }
    }
}

Decision back_to_planned_pay(const Life& life, int age) {
    Decision job{.name = "The raise ends", .kind = std::string{kinds::change_jobs}, .is_on = true, .from_age = age, .is_from_age_typed = true};
    Money total = life.pay.check.total;
    std::int64_t take_home = std::llround(amount_of(amounts_from(life.base), "pay"));
    std::int64_t retirement = std::llround(amount_of(amounts_from(life.base), "retirement"));
    for (const std::size_t i : paid_jobs(life)) {
        const Decision& held = life.decisions[i];
        if (start_age(held, *life.current_age) > age) {
            break;
        }
        total = held.pay->check.total;
        take_home = effect(held, "set:pay");
        retirement = effect(held, "set:retirement");
        job.effects.clear();
        carry_on(job, held, age - start_age(held, *life.current_age));
    }
    put_typed(job.effects, "comp", total.cents);
    put_typed(job.effects, "set:pay", take_home);
    put_typed(job.effects, "set:retirement", retirement);
    return job;
}

Result raise_for_a_while(const Life& given, const Life& life, const Holdings& today, int saved_by, std::int64_t more, int until) {
    const Life raised = with_more_in_jobs(given, life, more, until);
    const Result while_raised = work_out(raised, today, saved_by);
    const std::optional<std::size_t> stop = last_stop(life);
    const bool stops_first = while_raised.months && *while_raised.months <= until * 12.0;
    if (stop && start_age(life.decisions[*stop], *life.current_age) <= until && stops_first) {
        return while_raised;
    }
    Life ended = raised;
    std::optional<std::size_t> held;
    for (const std::size_t i : paid_jobs(life)) {
        held = start_age(life.decisions[i], *life.current_age) <= until ? std::optional{i} : held;
    }
    if (held && is_teaching(life.decisions[*held])) {
        put_typed(ended.decisions[*held].effects, "pension", 0);
    }
    ended.decisions.push_back(back_to_planned_pay(life, until));
    if (stop && start_age(life.decisions[*stop], *life.current_age) <= until) {
        Decision& retiring = ended.decisions[*stop];
        std::erase_if(retiring.effects, [](const LifeValue& value) { return value.item == from_savings_item; });
        retiring.from_age = until + 1;
        retiring.is_from_age_typed = true;
        return {.months = work_out(std::move(ended), today, saved_by).months, .saved = while_raised.saved};
    }
    Result result = work_out(std::move(ended), today, saved_by);
    result.months = stops_first ? while_raised.months : result.months;
    return result;
}

}

std::optional<int> months_sooner(const Life& given, const Extra& extra, const Holdings& today) {
    Life changed = with_event(given, *given.current_age, "add:pay", extra.yearly.cents, extra.until);
    changed = with_event(std::move(changed), *given.current_age, "one_off", extra.once.cents);
    const std::optional<double> before = work_out(given, today, oldest_age).months;
    const std::optional<double> after = work_out(std::move(changed), today, oldest_age).months;
    return before && after ? std::optional{static_cast<int>(std::llround(*before - *after))} : std::nullopt;
}

std::vector<Action> actions(const Life& given, const Life& life, const Holdings& today) {
    const Amounts base = amounts_from(life.base);
    const auto amount = [&](const char* item) { return std::llround(amount_of(base, item)); };
    const int now = *life.current_age;
    const std::optional<std::size_t> stop = last_stop(life);
    const int saved_by = std::min(stop ? start_age(life.decisions[*stop], now) : oldest_age, static_cast<int>(amount("end_age")));
    const std::int64_t less = amount("act_spend_less");
    const int later = std::min(now + static_cast<int>(amount("act_wait_years")), oldest_age);

    const Decision* lower_paid = first_lower_paid(life);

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
    plans.emplace_back("act_raise", with_more_in_jobs(given, life, amount("act_raise"), lower_paid ? start_age(*lower_paid, now) : oldest_age + 1));
    plans.emplace_back("act_earn_less", with_total(given, life.pay.check.total.cents - amount("act_earn_less")));
    plans.emplace_back("act_earn_less_always", with_more_in_jobs(given, life, -amount("act_earn_less_always"), oldest_age + 1));
    plans.emplace_back("act_401k", with_base(given, "own_401k", amount("act_401k")));

    std::future<Result> planned = std::async(std::launch::async, work_out, given, today, saved_by);
    std::vector<std::future<Result>> changed;
    for (auto& [item, plan] : plans) {
        changed.push_back(std::async(std::launch::async, work_out, std::move(plan), today, saved_by));
    }
    plans.emplace_back("act_raise_years", Life{});
    changed.push_back(std::async(std::launch::async, raise_for_a_while, std::cref(given), std::cref(life), std::cref(today), saved_by, amount("act_raise_for_years"),
                                 now + static_cast<int>(amount("act_raise_years"))));
    const Result before = planned.get();
    std::vector<Action> found;
    for (std::size_t i = 0; i < plans.size(); ++i) {
        const Result after = changed[i].get();
        Action action{.item = plans[i].first,
                      .until = plans[i].first == "act_raise" && lower_paid != nullptr ? lower_paid->name : std::string{}, .saved = after.saved - before.saved, .could_stop = before.months.has_value(), .can_stop = after.months.has_value()};
        if (before.months && after.months) {
            action.months = static_cast<int>(std::llround(*before.months - *after.months));
        }
        found.push_back(std::move(action));
    }
    return found;
}

}
