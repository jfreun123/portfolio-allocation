#include "app/life/checks.hpp"

#include "app/life/kids.hpp"

#include <algorithm>
#include <format>
#include <limits>
#include <string_view>
#include <vector>

namespace portfolio::app {

namespace {

constexpr int never = std::numeric_limits<int>::max();

struct Placed {
    Decision* decision = nullptr;
    int start = 0;
    int end = never;
    int typed = never;
};

const LifeValue* find_effect(const Decision& decision, std::string_view item) {
    const auto found = std::find_if(decision.effects.begin(), decision.effects.end(),
                                    [&](const LifeValue& effect) { return effect.item == item; });
    return found == decision.effects.end() ? nullptr : &*found;
}

bool has(const Decision& decision, std::string_view item) {
    return find_effect(decision, item) != nullptr;
}

bool stops_pay(const Decision& decision) {
    const LifeValue* pay = find_effect(decision, "set:pay");
    return pay != nullptr && pay->value == 0;
}

std::vector<Placed> place(Life& life) {
    const int now = life.current_age.value_or(0);
    std::vector<Placed> path;
    for (Decision& decision : life.decisions) {
        if (decision.is_on && !decision.is_waiting) {
            path.push_back({&decision, std::max(decision.from_age.value_or(now), now), decision.until_age.value_or(never), decision.from_age.value_or(never)});
        }
    }
    std::stable_sort(path.begin(), path.end(), [](const Placed& a, const Placed& b) {
        return a.decision->from_age.value_or(0) < b.decision->from_age.value_or(0);
    });
    for (Placed& placed : path) {
        for (const Placed& other : path) {
            if (other.decision->name == placed.decision->until_decision) {
                placed.end = other.start;
            }
        }
    }
    return path;
}

std::string replaced(const std::vector<Placed>& path, std::size_t index, std::string_view item, std::string_view what) {
    const Placed& placed = path[index];
    if (!has(*placed.decision, item)) {
        return {};
    }
    for (std::size_t later = index + 1; later < path.size(); ++later) {
        const Placed& other = path[later];
        if (has(*other.decision, item) && other.start <= placed.start && other.end >= placed.end) {
            return std::format("“{}” starts at the same age and replaces this {}, so it never counts. Turn one off, or "
                               "change an age.",
                               other.decision->name, what);
        }
    }
    return {};
}

std::string problem(const std::vector<Placed>& path, std::size_t index, int now) {
    const Placed& placed = path[index];
    const Decision& decision = *placed.decision;
    if (!decision.is_job && placed.end <= placed.start) {
        return std::format("This ends at {} but starts at {}, so it never happens.", placed.end, placed.start);
    }
    if (placed.typed < now) {
        return std::format("This is set to start at {}, but you're {}, so it counts from now.", placed.typed, now);
    }
    if (!decision.until_decision.empty() && placed.end == never) {
        return std::format("This is set to end when “{}” starts, but that is off, so it never ends.", decision.until_decision);
    }
    if (has(decision, "asset_price") && placed.end != never) {
        return std::format("You keep this home for good, since selling isn't counted. Ending it at {} brings your rent back too.",
                           placed.end);
    }
    const LifeValue* college = find_effect(decision, "kids_college");
    if (college != nullptr && college->value > 0 && placed.end < placed.start + kids_years(decision)) {
        return std::format("This ends at {}, before {} college at {}. Make it last {} years to count it all.",
                           placed.end, kids_count(decision) == 1 ? "your kid finishes" : "all your kids finish",
                           placed.start + kids_years(decision), kids_years(decision));
    }
    for (const auto& [item, what] : {std::pair{"set:pay", "pay"}, std::pair{"set:growth", "growth"}}) {
        if (const std::string text = replaced(path, index, item, what); !text.empty()) {
            return text;
        }
    }
    const LifeValue* pay = find_effect(decision, "set:pay");
    for (std::size_t earlier = 0; earlier < index; ++earlier) {
        const Placed& other = path[earlier];
        if (pay != nullptr && pay->value > 0 && stops_pay(*other.decision) &&
            (other.decision->is_job || other.end > placed.start)) {
            return std::format("This starts after “{}” at {}, so you would be back at work.", other.decision->name, other.start);
        }
        if (has(decision, "partner_comp") && has(*other.decision, "partner_comp") && other.end > placed.start) {
            return std::format("You would still be married from “{}” too.", other.decision->name);
        }
        if (has(decision, "asset_price") && has(*other.decision, "asset_price")) {
            return std::format("You would still own “{}” too. Selling a home is not counted.", other.decision->name);
        }
    }
    if (const LifeValue* until = find_effect(decision, "partner_until"); until != nullptr && until->value <= placed.start) {
        return std::format("Your partner stops working when you're {}, before this starts, so their pay never counts.", until->value);
    }
    if (has(decision, "partner_pay") && std::none_of(path.begin(), path.end(), [&](const Placed& other) {
            return has(*other.decision, "partner_comp") && other.start <= placed.start && other.end > placed.start;
        })) {
        return "You're not married yet at this age, so this never counts. Add Get married, or change an age.";
    }
    if (decision.kind == "Social Security" && placed.start < social_security_age) {
        return std::format("Social Security can't start before {}.", social_security_age);
    }
    return {};
}

}

void fill_warnings(Life& life) {
    for (Decision& decision : life.decisions) {
        if (decision.is_waiting) {
            decision.warning = decision.is_job ? "You never have that much saved before you stop working, so this never starts."
                                               : "You never have that much saved, so this never starts.";
        }
    }
    const std::vector<Placed> path = place(life);
    int retired = never;
    for (std::size_t i = 0; i < path.size(); ++i) {
        path[i].decision->warning = problem(path, i, life.current_age.value_or(0));
        if (stops_pay(*path[i].decision)) {
            retired = std::min(retired, path[i].start);
        }
    }
    if (life.steps.empty()) {
        return;
    }
    for (const LifeYear& year : life.steps.back().years) {
        const Money left = year.pay_today - year.costs_today;
        if (year.age >= retired || left.cents > -100'000) {
            continue;
        }
        if (!life.shortfall) {
            life.shortfall = Shortfall{year.age, year.age, Money{}};
        }
        life.shortfall->last_age = year.age;
        life.shortfall->worst = std::max(life.shortfall->worst, Money{-left.cents});
    }
}

}
