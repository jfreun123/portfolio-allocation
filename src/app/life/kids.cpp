#include "app/life/kids.hpp"

#include "app/life/path.hpp"

#include <algorithm>
#include <format>

namespace portfolio::app {

double kids_cost(const Decision& decision, const KidCost& cost, int since) {
    int paid_for = 0;
    for (const int kid_age : {since, since - kids_apart}) {
        paid_for += kid_age >= cost.from && kid_age < cost.until ? 1 : 0;
    }
    return static_cast<double>(effect(decision, cost.item) * paid_for);
}

std::vector<Milestone> kids_milestones(const Decision& decision, int born, std::optional<int> end) {
    const bool has_daycare = effect(decision, "kids_daycare") > 0;
    const bool has_school = effect(decision, "kids_school") > 0 || effect(decision, "kids_tuition") > 0;
    const bool has_college = effect(decision, "kids_college") > 0;
    std::vector<Milestone> found;
    if (!has_daycare && !has_school && !has_college) {
        return found;
    }
    found.push_back({born + kids_apart, "Second kid is born"});
    for (const auto& [kid, birth] : {std::pair{"First", born}, std::pair{"Second", born + kids_apart}}) {
        if (has_daycare || has_school) {
            found.push_back({birth + school_from, std::format("{} kid starts school", kid)});
        }
        if (has_college) {
            found.push_back({birth + college_from, std::format("{} kid starts college", kid)});
            found.push_back({birth + college_from + college_years, std::format("{} kid finishes college", kid)});
        } else if (has_school) {
            found.push_back({birth + college_from, std::format("{} kid finishes school", kid)});
        }
    }
    std::erase_if(found, [&](const Milestone& milestone) { return end && milestone.age > *end; });
    std::stable_sort(found.begin(), found.end(), [](const Milestone& a, const Milestone& b) { return a.age < b.age; });
    return found;
}

}
