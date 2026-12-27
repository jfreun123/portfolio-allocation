#include "app/life/retire.hpp"

#include <algorithm>

namespace portfolio::app {

namespace {

struct Ages {
    int first = 0;
    int last = 0;
};

Ages possible_ages(const Path& path, std::size_t index) {
    Ages ages{path.current_age, path.last_age()};
    for (std::size_t i = 0; i < path.decisions.size(); ++i) {
        if (i == index || !sets_pay(*path.decisions[i])) {
            continue;
        }
        const int start = path.start(*path.decisions[i]);
        if (i < index) {
            ages.first = std::max(ages.first, start);
        } else {
            ages.last = std::min(ages.last, start);
        }
    }
    if (const std::optional<int> end = path.end(*path.decisions[index])) {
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

std::optional<int> earliest_age(Path path, std::size_t index, Savings start, std::int64_t crash) {
    const Ages ages = possible_ages(path, index);
    Decision moved = *path.decisions[index];
    moved.effects.push_back({.item = "market_drop", .value = crash});
    path.decisions[index] = &moved;
    for (int age = ages.first; age <= ages.last; ++age) {
        moved.from_age = age;
        if (lasts(path, start)) {
            return age;
        }
    }
    return std::nullopt;
}

}
