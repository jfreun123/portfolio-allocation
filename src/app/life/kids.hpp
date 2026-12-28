/*
 * The kids of a decision, kids_apart years between one and the next, and what
 * each costs as they grow up. kids_years is how long that takes, from the first
 * being born to the last finishing college.
 *
 * since is how many years ago the first was born. The milestones name the kid,
 * so a budget that moves can say why.
 */
#pragma once

#include "app/life/life.hpp"

#include <array>
#include <string_view>

namespace portfolio::app {

struct KidCost {
    std::string_view item;
    int from = 0;
    int until = 0;
};

inline constexpr std::array kid_costs = {
    KidCost{"kids_daycare", 0, school_from},
    KidCost{"kids_tuition", school_from, college_from},
    KidCost{"kids_school", school_from, college_from},
    KidCost{"kids_college", college_from, college_from + college_years},
};

int kids_count(const Decision& decision);
int kids_years(const Decision& decision);
double kids_cost(const Decision& decision, const KidCost& cost, int since);
std::vector<Milestone> kids_milestones(const Decision& decision, int born, std::optional<int> end);

}
