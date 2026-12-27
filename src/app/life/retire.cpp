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

bool money_lasts(const Path& path, Savings start, int) {
    return lasts(path, start);
}

bool lasts(const Path& path, Savings start) {
    const LifeStep step = walk_with_benefits(path, start, Keep::UntilBroke);
    if (step.runs_out) {
        return false;
    }
    const LifeYear& last = step.years.back();
    return (last.net_worth_today + last.assets_today).cents >= wanted_at_end(path);
}

namespace {

class Stopping {
public:
    Stopping(Life life, std::size_t index, Savings start) : life_(std::move(life)), moved_(life_.decisions[index]), start_(start) {
        moved_.is_on = true;
        moved_.is_from_age_typed = true;
        std::erase_if(moved_.effects, [](const LifeValue& value) { return value.item == from_savings_item; });
        has_waits_ = std::any_of(life_.decisions.begin(), life_.decisions.end(), starts_by_savings);
        const Path planned = lay_out(life_);
        ages_ = possible_ages(planned, moved_);
        next_ = planned.next_job(moved_);
    }
    Stopping(const Stopping&) = delete;
    Stopping& operator=(const Stopping&) = delete;

    std::optional<int> earliest(const Passes& passes) {
        for (int age = ages_.first; age <= ages_.last; ++age) {
            const Path path = path_at(age);
            if (path.next_job(moved_) == next_ && passes(path, start_, age)) {
                return age;
            }
        }
        return std::nullopt;
    }

    int first_possible() const { return ages_.first; }

    double spare_at(int age) {
        const Path path = path_at(age);
        const std::vector<LifeYear> years = walk_with_benefits(path, start_).years;
        std::int64_t least = (years.back().net_worth_today + years.back().assets_today).cents - wanted_at_end(path);
        for (const LifeYear& year : years) {
            least = year.age > age ? std::min(least, year.net_worth_today.cents) : least;
        }
        return static_cast<double>(least);
    }

private:
    Path path_at(int age) {
        moved_.from_age = age;
        if (has_waits_) {
            settle_starts(life_, start_);
        }
        Path path = lay_out(life_);
        path.base["end_age"] = std::max(path.last_age(), long_life);
        return path;
    }

    Life life_;
    Decision& moved_;
    Savings start_;
    bool has_waits_ = false;
    Ages ages_;
    const Decision* next_ = nullptr;
};

}

std::optional<int> earliest_age(Life life, std::size_t index, Savings start, const Passes& passes) {
    return Stopping{std::move(life), index, start}.earliest(passes);
}

std::optional<double> months_to_stop(Life life, std::size_t index, Savings start) {
    Stopping stopping{std::move(life), index, start};
    const std::optional<int> age = stopping.earliest(money_lasts);
    if (!age || *age == stopping.first_possible()) {
        return age ? std::optional{*age * 12.0} : std::nullopt;
    }
    const double short_by = -stopping.spare_at(*age - 1);
    const double spare = std::max(stopping.spare_at(*age), 0.0);
    return (*age - (short_by > 0.0 ? spare / (spare + short_by) : 0.0)) * 12.0;
}

std::optional<std::size_t> last_stop(const Life& life) {
    std::optional<std::size_t> last;
    for (std::size_t i = 0; i < life.decisions.size(); ++i) {
        const Decision& decision = life.decisions[i];
        const bool can_stop = decision.is_on && !decision.is_waiting && stops_work(decision);
        if (can_stop && (!last || start_age(decision, *life.current_age) >= start_age(life.decisions[*last], *life.current_age))) {
            last = i;
        }
    }
    return last;
}

}
