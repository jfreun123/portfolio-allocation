#include "app/life.hpp"

#include "app/checks.hpp"
#include "app/life/actions.hpp"
#include "app/life/bets.hpp"
#include "app/life/defaults.hpp"
#include "app/life/file.hpp"
#include "app/life/items.hpp"
#include "app/life/retire.hpp"
#include "app/life/stages.hpp"
#include "app/life/templates.hpp"
#include "app/life/timing.hpp"
#include "app/life/walk.hpp"
#include "app/recheck.hpp"
#include "core/log.hpp"

#include <algorithm>
#include <cmath>

namespace portfolio::app {

namespace {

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

void fill_bet_amounts(Life& life, const Path& path) {
    for (const Decision* decision : path.decisions) {
        if (has_partner(*decision)) {
            put_fallback(life.base, "bad_divorce_age", path.start(*decision) + 10);
            put_fallback(life.base, "plan_b_partner_until", std::min<std::int64_t>(effect(*decision, "partner_until") + 5, oldest_age));
        }
        if (decision->kind == kinds::have_kids) {
            put_fallback(life.base, "bad_partner_stops", path.start(*decision));
        }
        if (owns_home(*decision)) {
            put_fallback(life.base, "plan_b_home_price", effect(*decision, "asset_price") / 4 * 3);
        }
    }
}

void fill_rent_without_home(Life& life) {
    for (const Decision& decision : life.decisions) {
        const LifeValue* rent = find_value(decision.effects, "set:expense:Rent / owning");
        if (decision.is_on && owns_home(decision) && rent != nullptr) {
            put_fallback(life.base, "plan_b_rent", rent->before.value_or(0));
            return;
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

void fill_earliest(Life& life, Savings start) {
    const std::int64_t crash = std::llround(amount_of(amounts_from(life.base), "crash"));
    for (std::size_t i = 0; i < life.decisions.size(); ++i) {
        Decision& decision = life.decisions[i];
        if (sets_pay(decision) && !decision.is_waiting) {
            decision.earliest = earliest_age(life, i, start, 0);
            decision.earliest_safe = earliest_age(life, i, start, crash);
        }
    }
}

std::optional<int> find_mistake(const Life& life, const Holdings& today) {
    const std::optional<int> mistake = recheck(life, life.steps.back(), today, false);
    if (mistake || !life.crashed) {
        return mistake;
    }
    return recheck(life, *life.crashed, today, true);
}

Path work_out(Life& life, Savings start) {
    settle_starts(life, start);
    Path path = lay_out(life);
    life.steps = add_one_by_one(path, start);
    life.without = leave_out_each(path, start);
    life.crashed = crash_when_work_stops(path, start);
    life.stages = split_stages(life.steps.back().years);
    fill_costs_before(life.decisions, path, life.steps.back().years);
    fill_rent_without_home(life);
    fill_bet_amounts(life, path);
    life.lasts_to = std::max(path.last_age(), long_life);
    return path;
}

void work_out_ticked(Life& life, const Holdings& today) {
    if (life.risks.as_ticked == nullptr) {
        return;
    }
    Life& ticked = *life.risks.as_ticked;
    fill_base(ticked, today);
    work_out(ticked, savings_today(today, ticked));
    ticked.mistake = find_mistake(ticked, today);
    life.mistake = life.mistake ? life.mistake : ticked.mistake;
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
    const Life given = life;
    fill_base(life, today);
    const Savings start = savings_today(today, life);
    if (!life.current_age) {
        fill_decisions(life, 0);
        return plan;
    }
    Path long_path = work_out(life, start);
    long_path.base["end_age"] = life.lasts_to;
    fill_left_behind(life, long_path, start);
    fill_earliest(life, start);

    life.risks = risks(given, life, today);
    life.actions = actions(given, life, today);
    check(life);
    life.mistake = find_mistake(life, today);
    work_out_ticked(life, today);
    log_result(life, watch.milliseconds());
    return plan;
}

}
