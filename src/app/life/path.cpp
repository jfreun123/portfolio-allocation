#include "app/life/path.hpp"

#include "app/life/teaching.hpp"

#include <cmath>

namespace portfolio::app {

int Path::last_age() const {
    return static_cast<int>(amount_of(base, "end_age"));
}

int Path::start(const Decision& decision) const {
    return start_age(decision, current_age);
}

std::optional<int> Path::end(const Decision& decision) const {
    if (decision.is_job) {
        const Decision* next = next_job(decision);
        return next == nullptr ? std::nullopt : std::optional{start(*next)};
    }
    if (decision.until_decision.empty()) {
        return decision.until_age;
    }
    for (const Decision* other : decisions) {
        if (other->name == decision.until_decision && other->name != decision.name) {
            return start(*other);
        }
    }
    return std::nullopt;
}

bool Path::covers(const Decision& decision, int age) const {
    if (age < start(decision)) {
        return false;
    }
    const std::optional<int> last = end(decision);
    return !last || age < *last;
}

std::vector<const Decision*> Path::active(int age) const {
    std::vector<const Decision*> found;
    for (const Decision* decision : decisions) {
        if (covers(*decision, age)) {
            found.push_back(decision);
        }
    }
    return found;
}

const Decision* Path::next_job(const Decision& decision) const {
    bool is_after = false;
    for (const Decision* other : decisions) {
        if (is_after && other->is_job) {
            return other;
        }
        is_after = is_after || other->name == decision.name;
    }
    return nullptr;
}

const Decision* Path::marriage(int age) const {
    for (const Decision* decision : decisions) {
        if (has_partner(*decision) && covers(*decision, age)) {
            return decision;
        }
    }
    return nullptr;
}

std::optional<int> Path::sold_at(const Decision& decision) const {
    const auto age = static_cast<int>(effect(decision, "asset_sold"));
    return owns_home(decision) && age > start(decision) ? std::optional{age} : std::nullopt;
}

bool Path::owns_home_at(const Decision& decision, int age) const {
    const std::optional<int> sold = sold_at(decision);
    return owns_home(decision) && (!sold || age < *sold);
}

Money Path::own_total(int age) const {
    Money total{std::llround(amount_of(base, "comp"))};
    for (const Decision* decision : decisions) {
        if (sets_pay(*decision) && covers(*decision, age)) {
            total = total_after(*decision, age - start(*decision));
        }
    }
    return total;
}

Money Path::partner_total(const Decision& marriage, int age) const {
    const Decision* job = &marriage;
    for (const Decision* decision : decisions) {
        const int begins = start(*decision);
        if (has_item(*decision, "partner_pay") && begins <= age && begins >= start(*job)) {
            job = decision;
        }
    }
    if (age >= effect(*job, "partner_until", long_life)) {
        return Money{};
    }
    return Money{effect(*job, job == &marriage ? "partner_comp" : "partner_pay")};
}

Partner Path::partner(const Decision& marriage, int age) const {
    return partner_adds(own_total(age), partner_total(marriage, age), pay_rules(base));
}

}
