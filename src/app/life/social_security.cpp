#include "app/life/social_security.hpp"

#include "app/benefits.hpp"
#include "app/life/items.hpp"
#include "app/life/templates.hpp"

#include <algorithm>
#include <cmath>

namespace portfolio::app {

bool is_social_security(const Decision& decision) {
    return decision.kind == kinds::social_security;
}

void fill_benefits(Decision& decision, const Path& path) {
    const int claimed = path.start(decision);
    const Decision* marriage = path.marriage(claimed);
    std::vector<Money> own_pay;
    std::vector<Money> partner_pay;
    for (int age = path.current_age; age < claimed; ++age) {
        own_pay.push_back(path.own_total(age));
        partner_pay.push_back(marriage == nullptr ? Money{} : path.partner_total(*marriage, age));
    }
    auto own = static_cast<double>(yearly_benefit(own_pay).cents);
    auto partner = static_cast<double>(yearly_benefit(partner_pay).cents);
    if (marriage != nullptr) {
        const double at_least_own = partner / 2.0;
        const double at_least_partner = own / 2.0;
        own = std::max(own, at_least_own);
        partner = std::max(partner, at_least_partner);
    }
    const double cut = std::clamp(effect(decision, "benefit_cut") / whole_percent, 0.0, 1.0);
    const double kept = claim_factor(claimed) * (1.0 - cut);
    if (has_item(decision, "add:pay")) {
        put_fallback(decision.effects, "add:pay", std::llround(own * kept));
    }
    if (has_item(decision, "partner_benefit")) {
        put_fallback(decision.effects, "partner_benefit", std::llround(partner * kept));
    }
}

}
