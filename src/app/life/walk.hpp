/*
 * Lives a path out one year at a time, from now to its last age.
 *
 * Each year starts from what life costs now and goes through the same steps:
 * the decisions that set an amount, then those that add to one, the partner's
 * money, cuts to spending, and costs that come with kids, health and a home.
 * What is left is invested, and savings grow into the next year.
 *
 * Every cost in the budget creeps up while there is pay, counted from the age it
 * was set: now for what life costs now, the start of a decision for its costs.
 *
 * Keep is how much of it the caller needs. Budget also lists every line of the
 * budget and which decision it came from. UntilBroke stops at the first year the
 * money has run out, for a caller that only asks whether it lasts.
 *
 * A Flow is what moves in and out of savings in a year, in the money of that
 * year. None of it depends on how savings did, so the same flows can be lived
 * through again with other growth. SavingsRules does a year of that.
 */
#pragma once

#include "app/life/path.hpp"

namespace portfolio::app {

enum class Keep { Years, Budget, UntilBroke };

struct Savings {
    double open = 0.0;
    double retirement = 0.0;

    double total() const { return open + retirement; }
    void fall_to(double kept);
    void draw_on_retirement(double lost_to_tax);
    void grow(double growth, double lost_to_tax);
};

struct SavingsRules {
    double tax_drag = 0.0;
    double withdraw_tax = 0.0;

    explicit SavingsRules(const Path& path);
    void open_year(Savings& savings, const Flow& flow) const;
    void close_year(Savings& savings, const Flow& flow, double growth) const;
};

bool has_run_out(const Savings& savings);
LifeStep walk(const Path& path, Savings savings, Keep keep = Keep::Years);
LifeStep walk_with_benefits(Path path, Savings savings, Keep keep = Keep::Years);

}
