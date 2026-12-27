#include "app/life/retire.hpp"

#include "app/life/items.hpp"
#include "app/life/timing.hpp"

#include <algorithm>

namespace portfolio::app {

namespace {

struct Ages {
    int first = 0;
    int last = 0;
};

Ages possible_ages(const Path& path, const Decision& moved) {
    Ages ages{path.current_age, std::max(path.last_age(), long_life)};
    bool is_after = false;
    for (const Decision* decision : path.decisions) {
        if (decision == &moved) {
            is_after = true;
        } else if (sets_pay(*decision) && is_after) {
            ages.last = std::min(ages.last, path.start(*decision));
        } else if (sets_pay(*decision)) {
            ages.first = std::max(ages.first, path.start(*decision));
        }
    }
    if (const std::optional<int> end = path.end(moved)) {
        ages.last = std::min(ages.last, *end - 1);
    }
    return ages;
}

}

std::int64_t wanted_at_end(const Path& path) {
    std::int64_t most = 0;
    for (const Decision* decision : path.decisions) {
        most = std::max(most, effect(*decision, "leave"));
    }
    return most;
}

bool lasts(const Path& path, Savings start) {
    const LifeStep step = walk_with_benefits(path, start);
    const LifeYear& last = step.years.back();
    return !step.runs_out && (last.net_worth_today + last.assets_today).cents >= wanted_at_end(path);
}

std::optional<int> earliest_age(Life life, std::size_t index, Savings start, std::int64_t crash) {
    Decision& moved = life.decisions[index];
    moved.is_on = true;
    moved.is_from_age_typed = true;
    std::erase_if(moved.effects, [](const LifeValue& value) { return value.item == from_savings_item; });
    moved.effects.push_back({.item = "market_drop", .value = crash});
    const bool has_waits = std::any_of(life.decisions.begin(), life.decisions.end(), starts_by_savings);
    const Path planned = lay_out(life);
    const Ages ages = possible_ages(planned, moved);
    const Decision* next = planned.next_job(moved);
    for (int age = ages.first; age <= ages.last; ++age) {
        moved.from_age = age;
        if (has_waits) {
            settle_starts(life, start);
        }
        Path path = lay_out(life);
        path.base["end_age"] = std::max(path.last_age(), long_life);
        if (path.next_job(moved) == next && lasts(path, start)) {
            return age;
        }
    }
    return std::nullopt;
}

}
