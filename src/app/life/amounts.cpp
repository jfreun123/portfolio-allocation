#include "app/life/amounts.hpp"

#include "app/life/items.hpp"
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

}
