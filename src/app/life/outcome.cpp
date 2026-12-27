#include "app/life/outcome.hpp"

#include "app/life/changes.hpp"
#include "app/life/defaults.hpp"
#include "app/life/retire.hpp"
#include "app/life/templates.hpp"
#include "app/life/timing.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace portfolio::app {

namespace {

constexpr int most_spending_cut = 90;

std::optional<int> earliest_to_stop(Life life, Savings start) {
    const auto replaced = std::find_if(life.decisions.begin(), life.decisions.end(), [](const Decision& decision) { return decision.is_on && decision.name == replaced_job; });
    if (replaced != life.decisions.end()) {
        const int replaced_at = start_age(*replaced, *life.current_age);
        Life before = life;
        before.decisions[static_cast<std::size_t>(replaced - life.decisions.begin())].is_on = false;
        const std::optional<int> earliest = earliest_to_stop(std::move(before), start);
        if (earliest && *earliest <= replaced_at) {
            return earliest;
        }
    }
    const std::optional<std::size_t> last = last_stop(life);
    return last ? earliest_age(std::move(life), *last, start) : std::nullopt;
}

Savings fill_in(Life& plan, const Holdings& today) {
    fill_base(plan, today);
    const Savings start = savings_today(today, plan);
    settle_starts(plan, start);
    return start;
}

}

Outcome outcome(Life life, const Holdings& today) {
    const Savings start = fill_in(life, today);
    const Path path = lay_out(life);
    const std::optional<int> runs_out = walk_with_benefits(path, start).runs_out;
    return {.runs_out = runs_out, .earliest = earliest_to_stop(std::move(life), start)};
}

Trace trace(Life life, const Holdings& today) {
    const Savings start = fill_in(life, today);
    const Path path = lay_out(life);
    Trace found{.wanted = wanted_at_end(path)};
    for (const LifeYear& year : walk_with_benefits(path, start).years) {
        found.years.emplace_back(year.net_worth_today, year.assets_today);
    }
    return found;
}

Story tell(Life life, const Holdings& today) {
    fill_in(life, today);
    const Path path = lay_out(life);
    Story story{.pay = {{path.current_age, life.pay.check.total}}};
    story.growth = std::llround(amount_of(path.base, "growth"));
    story.raise = std::llround(amount_of(path.base, "raise"));
    for (const Decision* decision : path.decisions) {
        const int age = path.start(*decision);
        if (decision->is_job) {
            const Money total = decision->pay && !stops_work(*decision) ? decision->pay->check.total : Money{};
            if (story.pay.back().age == age) {
                story.pay.pop_back();
            }
            story.pay.push_back({age, total});
        }
        if (has_partner(*decision) && !story.married) {
            story.married = age;
            story.partner_pay = Money{effect(*decision, "partner_comp")};
            const std::int64_t until = effect(*decision, "partner_until");
            story.partner_until = until > age ? std::optional{static_cast<int>(until)} : std::nullopt;
        }
        if (decision->kind == kinds::have_kids && !story.first_kid) {
            story.first_kid = age;
        }
    }
    return story;
}

std::optional<int> room_to_spend(Life life, int age, const Holdings& today) {
    const Savings start = fill_in(life, today);
    Path path = lay_out(life);
    path.base["end_age"] = std::max(path.last_age(), long_life);
    Decision change;
    const auto spot = std::find_if(path.decisions.begin(), path.decisions.end(), [&](const Decision* decision) { return path.start(*decision) > age; });
    path.decisions.insert(spot, &change);
    const auto works = [&](int percent) {
        change = spending_change(age, (100 + percent) * 100);
        return lasts(path, start);
    };
    int fits = -most_spending_cut;
    int too_much = most_spending_rise + 1;
    if (!works(fits)) {
        return std::nullopt;
    }
    while (too_much - fits > 1) {
        const int middle = std::midpoint(fits, too_much);
        (works(middle) ? fits : too_much) = middle;
    }
    return fits;
}

}
