/*
 * The decisions that are on, in order, and the questions the rest of the plan
 * asks about them: who is active at an age, when a decision ends, and what each
 * person earns.
 *
 * A Path holds no results and changes nothing, so another plan is just another
 * Path: the same one with a decision left out, moved, or swapped for a copy.
 * The decisions belong to the caller and have to outlive it.
 */
#pragma once

#include "app/life.hpp"

#include <map>
#include <string_view>

namespace portfolio::app {

using Amounts = std::map<std::string, double>;

double amount_of(const Amounts& amounts, const std::string& name);
double rate_of(const Amounts& amounts, const std::string& name);
double grown(double rate, int years);
Amounts amounts_from(const std::vector<LifeValue>& values);
PayRules pay_rules(const Amounts& base);

const LifeValue* find_value(const std::vector<LifeValue>& values, std::string_view item);
void put_typed(std::vector<LifeValue>& values, const std::string& item, std::int64_t value);
void put_fallback(std::vector<LifeValue>& values, const std::string& item, std::int64_t value);

std::int64_t effect(const Decision& decision, std::string_view item, std::int64_t missing = 0);
bool has_item(const Decision& decision, std::string_view item);
bool sets_pay(const Decision& decision);
bool has_partner(const Decision& decision);
bool owns_home(const Decision& decision);
bool yields_to_kids(const Decision& decision, std::string_view item);
int start_age(const Decision& decision, int current_age);

struct Path {
    Amounts base;
    std::vector<const Decision*> decisions;
    int current_age = 0;

    int last_age() const;
    int start(const Decision& decision) const;
    std::optional<int> end(const Decision& decision) const;
    bool covers(const Decision& decision, int age) const;
    std::vector<const Decision*> active(int age) const;
    const Decision* next_job(const Decision& decision) const;
    const Decision* marriage(int age) const;
    std::optional<int> sold_at(const Decision& decision) const;
    bool owns_home_at(const Decision& decision, int age) const;

    Money own_total(int age) const;
    Money partner_total(const Decision& marriage, int age) const;
    Partner partner(const Decision& marriage, int age) const;
};

}
