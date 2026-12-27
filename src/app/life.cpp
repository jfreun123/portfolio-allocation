#include "app/life.hpp"

#include "app/checks.hpp"
#include "app/life/defaults.hpp"
#include "app/life/file.hpp"
#include "app/life/items.hpp"
#include "app/life/kids.hpp"
#include "app/life/retire.hpp"
#include "app/life/social_security.hpp"
#include "app/life/stages.hpp"
#include "app/life/templates.hpp"
#include "app/life/walk.hpp"
#include "app/recheck.hpp"
#include "core/log.hpp"

#include <algorithm>
#include <cmath>

namespace portfolio::app {

namespace {

Savings savings_today(const Holdings& today, const Life& life) {
    const LifeValue* typed = find_value(life.base, "start");
    const auto worth = static_cast<double>(today.net_worth.cents);
    const double total = typed == nullptr ? worth : static_cast<double>(typed->value);
    const double part = worth <= 0.0 ? 0.0 : std::clamp(static_cast<double>(today.retirement.cents) / worth, 0.0, 1.0);
    return {.open = total * (1.0 - part), .retirement = total * part};
}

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
        if (decision.is_on) {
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

std::vector<LifeStep> add_one_by_one(const Path& path, Savings start) {
    Path so_far = path;
    so_far.decisions.clear();
    std::vector<LifeStep> steps;
    steps.push_back(walk_with_benefits(so_far, start, path.decisions.empty()));
    for (const Decision* decision : path.decisions) {
        so_far.decisions.push_back(decision);
        const bool is_last = so_far.decisions.size() == path.decisions.size();
        steps.push_back(walk_with_benefits(so_far, start, is_last));
        steps.back().decision = decision->name;
    }
    return steps;
}

std::vector<LifeStep> leave_out_each(const Path& path, Savings start) {
    std::vector<LifeStep> steps;
    for (const Decision* decision : path.decisions) {
        Path others = path;
        std::erase(others.decisions, decision);
        steps.push_back(walk_with_benefits(others, start));
        steps.back().decision = decision->name;
    }
    return steps;
}

void fill_costs_before(std::vector<Decision>& decisions, const Path& path, const std::vector<LifeYear>& years) {
    for (Decision& decision : decisions) {
        const int earlier = path.start(decision) - path.current_age - 1;
        for (LifeValue& change : decision.effects) {
            if (!change.item.starts_with(set_expense_prefix)) {
                continue;
            }
            const std::string cost = change.item.substr(set_prefix.size());
            change.before = std::llround(amount_of(path.base, cost));
            if (earlier < 0 || years.empty()) {
                continue;
            }
            const std::vector<BudgetLine>& budget = years[std::min(static_cast<std::size_t>(earlier), years.size() - 1)].budget;
            const auto line = std::find_if(budget.begin(), budget.end(), [&](const BudgetLine& known) { return known.item == cost; });
            change.before = line == budget.end() ? 0 : line->amount.cents;
        }
    }
}

std::optional<LifeStep> crash_when_work_stops(const Path& path, Savings start) {
    const auto last_job = std::find_if(path.decisions.rbegin(), path.decisions.rend(), [](const Decision* decision) { return decision->is_job; });
    if (last_job == path.decisions.rend() || effect(**last_job, "set:pay") != 0 || path.start(**last_job) > path.last_age()) {
        return std::nullopt;
    }
    Decision struck = **last_job;
    struck.effects.push_back({.item = "market_drop", .value = std::llround(amount_of(path.base, "crash"))});
    Path crashed = path;
    std::replace(crashed.decisions.begin(), crashed.decisions.end(), *last_job, static_cast<const Decision*>(&struck));
    LifeStep step = walk_with_benefits(crashed, start);
    step.decision = struck.name;
    return step;
}

void fill_left_behind(Life& life, const Path& long_path, Savings start) {
    const LifeStep step = walk_with_benefits(long_path, start);
    if (step.runs_out || step.years.empty()) {
        return;
    }
    const LifeYear& last = step.years.back();
    life.left_in_home = last.assets_today;
    life.left_behind = last.net_worth_today + last.assets_today;
}

std::size_t place_on(Path& path, const Decision& decision) {
    auto place = std::find(path.decisions.begin(), path.decisions.end(), &decision);
    if (place == path.decisions.end()) {
        place = std::find_if(path.decisions.begin(), path.decisions.end(), [&](const Decision* other) {
            return other->from_age.value_or(0) > decision.from_age.value_or(0);
        });
        place = path.decisions.insert(place, &decision);
    }
    return static_cast<std::size_t>(place - path.decisions.begin());
}

void fill_earliest(std::vector<Decision>& decisions, const Path& long_path, Savings start) {
    const std::int64_t crash = std::llround(amount_of(long_path.base, "crash"));
    for (Decision& decision : decisions) {
        if (!sets_pay(decision)) {
            continue;
        }
        Path path = long_path;
        const std::size_t index = place_on(path, decision);
        decision.earliest = earliest_age(path, index, start, 0);
        decision.earliest_safe = earliest_age(path, index, start, crash);
    }
}

std::optional<int> find_mistake(const Life& life, const Holdings& today) {
    const std::optional<int> mistake = recheck(life, life.steps.back(), today, false);
    if (mistake || !life.crashed) {
        return mistake;
    }
    return recheck(life, *life.crashed, today, true);
}

void log_result(const Life& life, double milliseconds) {
    log(LogLevel::Info, "plan: worked out {} decisions, {} on, in {:.0f} ms", life.decisions.size(), life.steps.size() - 1, milliseconds);
    if (life.mistake) {
        log(LogLevel::Error, "plan: the two ways of working it out disagree from age {}", *life.mistake);
    }
    for (const Decision& decision : life.decisions) {
        if (!decision.warning.empty()) {
            log(LogLevel::Warning, "plan: '{}' has a warning", decision.name);
        }
    }
}

}

std::expected<Life, std::string> life(const std::filesystem::path& data_dir, const Holdings& today,
                                      std::optional<int> age_from_birth) {
    const Stopwatch watch;
    const auto table = read_life(data_dir);
    if (!table) {
        return std::unexpected(table.error());
    }
    auto plan = read_plan(*table);
    if (!plan) {
        return plan;
    }
    Life& life = *plan;
    const LifeValue* typed_age = find_value(life.base, "current_age");
    life.current_age = typed_age == nullptr ? age_from_birth : static_cast<int>(typed_age->value);
    fill_base(life, today);
    fill_decisions(life, life.current_age.value_or(0));
    if (!life.current_age) {
        return plan;
    }
    settle_ends(life.decisions, *life.current_age);

    const Savings start = savings_today(today, life);
    const Path path = path_through(life);
    fill_from_path(life.decisions, path);
    life.steps = add_one_by_one(path, start);
    life.without = leave_out_each(path, start);
    life.crashed = crash_when_work_stops(path, start);
    life.stages = split_stages(life.steps.back().years);
    fill_costs_before(life.decisions, path, life.steps.back().years);

    life.lasts_to = std::max(path.last_age(), long_life);
    Path long_path = path;
    long_path.base["end_age"] = life.lasts_to;
    fill_left_behind(life, long_path, start);
    fill_earliest(life.decisions, long_path, start);

    check(life);
    life.mistake = find_mistake(life, today);
    log_result(life, watch.milliseconds());
    return plan;
}

}
