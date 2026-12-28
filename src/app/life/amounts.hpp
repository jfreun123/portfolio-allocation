/*
 * The amounts a plan is made of, looked up by name.
 *
 * Amounts are the figures of life now, by item. effect is one change a decision
 * makes, and the questions below it say what kind of decision it is by what it
 * changes. A missing amount is zero.
 *
 * put_typed sets what the person typed. put_fallback sets what stands in for it,
 * and only shows when nothing was typed.
 */
#pragma once

#include "app/life/life.hpp"

#include <map>
#include <string>
#include <string_view>
#include <vector>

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

}
