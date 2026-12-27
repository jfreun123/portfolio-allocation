/*
 * Two kids, kids_apart years apart, and what each costs as they grow up.
 *
 * since is how many years ago the first was born. The milestones name the kid,
 * so a budget that moves can say why.
 */
#pragma once

#include "app/life.hpp"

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

double kids_cost(const Decision& decision, const KidCost& cost, int since);
std::vector<Milestone> kids_milestones(const Decision& decision, int born, std::optional<int> end);

}
