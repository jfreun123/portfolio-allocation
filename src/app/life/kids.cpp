#include "app/life/kids.hpp"

#include "app/life/path.hpp"

#include <algorithm>
#include <format>

namespace portfolio::app {

namespace {

constexpr std::array places = {"First", "Second", "Third", "Fourth", "Fifth", "Sixth", "Seventh", "Eighth"};

int years_apart(const Decision& decision) {
    return static_cast<int>(effect(decision, "kids_apart", usual_kids_apart));
}

std::string name_of(int kid, int count) {
    return count == 1 ? "Your kid" : std::format("{} kid", places[static_cast<std::size_t>(kid)]);
}

}

int kids_count(const Decision& decision) {
    return std::clamp(static_cast<int>(effect(decision, "kids_count", usual_kids)), 1, static_cast<int>(places.size()));
}

int kids_years(const Decision& decision) {
    return years_apart(decision) * (kids_count(decision) - 1) + college_from + college_years;
}

double kids_cost(const Decision& decision, const KidCost& cost, int since) {
    int paid_for = 0;
    for (int kid = 0; kid < kids_count(decision); ++kid) {
        const int kid_age = since - kid * years_apart(decision);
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
    const int count = kids_count(decision);
    const int apart = years_apart(decision);
    const bool is_together = count > 1 && apart == 0;
    for (int place = 0; place < (is_together ? 1 : count); ++place) {
        const std::string kid = is_together ? "Every kid" : name_of(place, count);
        const int birth = born + place * apart;
        if (place > 0) {
            found.push_back({birth, std::format("{} is born", kid)});
        }
        if (has_daycare || has_school) {
            found.push_back({birth + school_from, std::format("{} starts school", kid)});
        }
        if (has_college) {
            found.push_back({birth + college_from, std::format("{} starts college", kid)});
            found.push_back({birth + college_from + college_years, std::format("{} finishes college", kid)});
        } else if (has_school) {
            found.push_back({birth + college_from, std::format("{} finishes school", kid)});
        }
    }
    std::erase_if(found, [&](const Milestone& milestone) { return end && milestone.age > *end; });
    std::stable_sort(found.begin(), found.end(), [](const Milestone& a, const Milestone& b) { return a.age < b.age; });
    return found;
}

}
