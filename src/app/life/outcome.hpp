/*
 * How a whole plan turns out, starting from the plan as it was read. Each of
 * these fills in the amounts, lays the plan out and walks it.
 *
 * outcome is when the money runs out and the earliest age work could stop. A
 * plan whose job is lost for good can also stop before that happens.
 *
 * trace is the worth of every year, to tell whether two plans differ at all.
 *
 * tell is what happens in the plan, to put in words.
 *
 * room_to_spend is how many percent more, or less when negative, could be spent
 * from an age on with everything else left where it is planned.
 */
#pragma once

#include "app/life/walk.hpp"

#include <utility>

namespace portfolio::app {

struct Trace {
    std::vector<std::pair<Money, Money>> years;
    std::int64_t wanted = 0;

    bool operator==(const Trace&) const = default;
};

Outcome outcome(Life life, const Holdings& today);
Trace trace(Life life, const Holdings& today);
Story tell(Life life, const Holdings& today);
std::optional<int> room_to_spend(Life life, int age, const Holdings& today);

}
