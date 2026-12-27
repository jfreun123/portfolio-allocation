#include "app/life/path.hpp"

#include "app/life/items.hpp"
#include "app/life/teaching.hpp"
#include "app/life/templates.hpp"

#include <algorithm>
#include <cmath>

namespace portfolio::app {

namespace {

LifeValue& find_or_add(std::vector<LifeValue>& values, const std::string& item) {
    for (LifeValue& value : values) {
        if (value.item == item) {
            return value;
        }
    }
    return values.emplace_back(LifeValue{.item = item, .is_typed = false});
}

}

double amount_of(const Amounts& amounts, const std::string& name) {
    const auto found = amounts.find(name);
    return found == amounts.end() ? 0.0 : found->second;
}

double rate_of(const Amounts& amounts, const std::string& name) {
    return amount_of(amounts, name) / whole_percent;
}

double grown(double rate, int years) {
    return std::pow(1.0 + rate, years);
}

Amounts amounts_from(const std::vector<LifeValue>& values) {
    Amounts amounts;
    for (const LifeValue& value : values) {
        amounts[value.item] = static_cast<double>(value.value);
    }
    return amounts;
}

PayRules pay_rules(const Amounts& base) {
    return {.is_married = amount_of(base, "married") != 0.0,
            .own_rate = std::max(rate_of(base, "own_401k"), 0.0),
            .match_rate = std::max(rate_of(base, "match_401k"), 0.0)};
}

const LifeValue* find_value(const std::vector<LifeValue>& values, std::string_view item) {
    const auto found = std::find_if(values.begin(), values.end(), [&](const LifeValue& value) { return value.item == item; });
    return found == values.end() ? nullptr : &*found;
}

void put_typed(std::vector<LifeValue>& values, const std::string& item, std::int64_t value) {
    LifeValue& entry = find_or_add(values, item);
    entry.value = value;
    entry.is_typed = true;
}

void put_fallback(std::vector<LifeValue>& values, const std::string& item, std::int64_t value) {
    LifeValue& entry = find_or_add(values, item);
    entry.fallback = value;
    if (!entry.is_typed) {
        entry.value = value;
    }
}

std::int64_t effect(const Decision& decision, std::string_view item, std::int64_t missing) {
    const LifeValue* found = find_value(decision.effects, item);
    return found == nullptr ? missing : found->value;
}

bool has_item(const Decision& decision, std::string_view item) {
    return find_value(decision.effects, item) != nullptr;
}

bool sets_pay(const Decision& decision) {
    return has_item(decision, "set:pay");
}

bool has_partner(const Decision& decision) {
    return has_item(decision, "partner_comp");
}

bool owns_home(const Decision& decision) {
    return effect(decision, "asset_price") > 0;
}

bool yields_to_kids(const Decision& decision, std::string_view item) {
    return (decision.kind == kinds::retire || decision.kind == kinds::marry) && item.starts_with(set_expense_prefix);
}

int start_age(const Decision& decision, int current_age) {
    return std::max(decision.from_age.value_or(current_age), current_age);
}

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
