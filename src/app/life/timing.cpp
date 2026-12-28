#include "app/life/timing.hpp"

#include "app/life/defaults.hpp"
#include "app/life/items.hpp"
#include "app/life/kids.hpp"
#include "app/life/social_security.hpp"
#include "app/life/teaching.hpp"
#include "app/life/templates.hpp"

#include <algorithm>

namespace portfolio::app {

namespace {

void settle_ends(std::vector<Decision>& decisions, int current_age) {
    for (Decision& decision : decisions) {
        decision.is_job = sets_pay(decision) && is_job_kind(decision.kind);
        if (decision.is_job) {
            decision.until_age.reset();
            decision.for_years.reset();
            decision.until_decision.clear();
        }
        if (decision.for_years) {
            decision.until_age = start_age(decision, current_age) + *decision.for_years;
        }
    }
}

Path path_through(const Life& life) {
    Path path{.base = amounts_from(life.base), .decisions = {}, .current_age = *life.current_age};
    for (const Decision& decision : life.decisions) {
        if (decision.is_on && !decision.is_waiting) {
            path.decisions.push_back(&decision);
        }
    }
    std::stable_sort(path.decisions.begin(), path.decisions.end(), [](const Decision* a, const Decision* b) {
        return a->from_age.value_or(0) < b->from_age.value_or(0);
    });
    return path;
}

void link_jobs(std::vector<Decision>& decisions, const Path& path) {
    for (Decision& decision : decisions) {
        const Decision* next = decision.is_on && decision.is_job ? path.next_job(decision) : nullptr;
        if (next != nullptr) {
            decision.until_decision = next->name;
        }
    }
}

void fill_partner(Decision& decision, const Path& path) {
    const int age = path.start(decision);
    if (has_partner(decision)) {
        decision.partner = path.partner(decision, age);
        return;
    }
    if (!decision.is_on || !has_item(decision, "partner_pay")) {
        return;
    }
    if (const Decision* marriage = path.marriage(age)) {
        decision.partner = path.partner(*marriage, age);
    }
}

void fill_from_path(std::vector<Decision>& decisions, const Path& path) {
    link_jobs(decisions, path);
    for (Decision& decision : decisions) {
        fill_partner(decision, path);
        fill_pension(decision, {path.start(decision), path.end(decision)}, rate_of(path.base, "raise"));
        if (decision.is_on && decision.kind == kinds::have_kids) {
            decision.milestones = kids_milestones(decision, path.start(decision), path.end(decision));
        }
    }
    for (Decision& decision : decisions) {
        if (is_social_security(decision)) {
            fill_benefits(decision, path);
        }
    }
}

struct Start {
    std::size_t index = 0;
    int age = 0;
};

std::optional<int> work_stops(const Path& path) {
    for (const Decision* decision : path.decisions) {
        if (stops_work(*decision)) {
            return path.start(*decision);
        }
    }
    return std::nullopt;
}

std::optional<Start> next_start(Life life, Savings start) {
    const Path path = lay_out(life);
    const LifeStep step = walk_with_benefits(path, start);
    const int stops = work_stops(path).value_or(oldest_age + 1);
    for (const LifeYear& year : step.years) {
        for (std::size_t i = 0; i < life.decisions.size(); ++i) {
            const Decision& decision = life.decisions[i];
            const bool is_in_time = !decision.is_job || year.age < stops;
            if (decision.is_waiting && is_in_time && year.net_worth_today.cents >= effect(decision, from_savings_item)) {
                return Start{i, year.age};
            }
        }
    }
    return std::nullopt;
}

}

Savings savings_today(const Holdings& today, const Life& life) {
    const LifeValue* typed = find_value(life.base, "start");
    const auto worth = static_cast<double>(today.net_worth.cents);
    const double total = typed == nullptr ? worth : static_cast<double>(typed->value);
    const double part = worth <= 0.0 ? 0.0 : std::clamp(static_cast<double>(today.retirement.cents) / worth, 0.0, 1.0);
    return {.open = total * (1.0 - part), .retirement = total * part};
}

bool starts_by_savings(const Decision& decision) {
    return decision.is_on && effect(decision, from_savings_item) > 0;
}

bool stops_work(const Decision& decision) {
    return decision.is_job && effect(decision, "set:pay") == 0;
}

Path lay_out(Life& life) {
    fill_decisions(life, *life.current_age);
    settle_ends(life.decisions, *life.current_age);
    Path path = path_through(life);
    fill_from_path(life.decisions, path);
    return path;
}

void settle_starts(Life& life, Savings start) {
    for (Decision& decision : life.decisions) {
        if (starts_by_savings(decision)) {
            decision.is_waiting = true;
            decision.from_age = oldest_age + 1;
        }
    }
    while (std::any_of(life.decisions.begin(), life.decisions.end(), [](const Decision& decision) { return decision.is_waiting; })) {
        const std::optional<Start> next = next_start(life, start);
        if (!next) {
            return;
        }
        life.decisions[next->index].is_waiting = false;
        life.decisions[next->index].from_age = next->age;
    }
}

}
