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

#include "app/life/amounts.hpp"
#include "app/life/life.hpp"

#include <optional>
#include <vector>

namespace portfolio::app {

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
