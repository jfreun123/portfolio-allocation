/*
 * What each bet and each part of Plan B does to a plan.
 *
 * Facts are what the plan says before anything goes better or worse: the best
 * job, the job after it, when work stops, and the size typed for each bet.
 *
 * Every change edits a plan on its own and leaves the rest as it finds it, so
 * any of them can be made one after another. Those that take an age are things
 * to do about it, and only touch what is still ahead at that age. A change that
 * cannot happen, such as a divorce before the wedding, leaves the plan as it is.
 */
#pragma once

#include "app/life/items.hpp"
#include "app/life/path.hpp"

#include <algorithm>
#include <cstddef>

namespace portfolio::app {

inline constexpr std::string_view replaced_job = "AI takes your job";

struct Facts {
    explicit Facts(const Life& life);

    int begins(std::size_t index) const;
    int begins(const Life& plan, std::size_t index) const;
    int best_job_ends_by() const;
    std::int64_t amount(const std::string& item) const;
    double rate(const std::string& item) const;
    int years(const std::string& item) const;

    template <typename Test>
    std::optional<std::size_t> first(Test test) const {
        std::optional<std::size_t> found;
        for (std::size_t i = 0; i < life.decisions.size(); ++i) {
            if (is_planned(i) && test(life.decisions[i]) && begins(i) > now && (!found || begins(i) < begins(*found))) {
                found = i;
            }
        }
        return found;
    }

    const Life& life;
    Amounts base;
    int now = 0;
    int stops = oldest_age + 1;
    std::optional<std::size_t> best;
    std::optional<std::size_t> next;
    std::optional<std::size_t> retires;

private:
    bool is_planned(std::size_t index) const;
};

bool is_paid_job(const Decision& decision);
std::int64_t added_by_kids(const LifeValue& change);
Decision spending_change(int age, std::int64_t percent_kept);

class Changes {
public:
    explicit Changes(const Facts& facts) : facts_(facts) {}

    void never_comes(Life& plan) const;
    void comes_late(Life& plan) const;
    void ends_early(Life& plan) const;
    void lose_job(Life& plan) const;
    void is_replaced(Life& plan) const;
    void never_marry(Life& plan) const;
    void partner_earns_less(Life& plan) const;
    void partner_earns_more(Life& plan) const;
    void kids_come_early(Life& plan) const;
    void grow_less(Life& plan) const;
    void kids_cost_more(Life& plan) const;
    void get_sick(Life& plan) const;
    void help_a_parent(Life& plan) const;
    void need_care(Life& plan) const;
    void stay_flat(Life& plan) const;
    void earn_on_the_side(Life& plan) const;
    void divorce(Life& plan) const;
    void partner_stops(Life& plan) const;
    void partner_works_longer(Life& plan, int) const;
    void retire_at(Life& plan, int age) const;
    void buy_earlier(Life& plan, int age) const;
    void buy_later(Life& plan, int age) const;
    void buy_cheaper(Life& plan, int age) const;
    void home_costs_more(Life& plan) const;
    void family_helps(Life& plan) const;
    void college_costs_less(Life& plan) const;
    void comes_early(Life& plan) const;
    void creep_more(Life& plan) const;
    void creep_less(Life& plan) const;
    void job_pays_less(Life& plan) const;
    void job_pays_more(Life& plan) const;
    void get_windfall(Life& plan) const;
    void grow_more(Life& plan) const;
    void prices_rise_less(Life& plan) const;
    void market_falls(Life& plan) const;
    void prices_rise(Life& plan) const;
    void no_benefits(Life& plan) const;
    void spend_less(Life& plan, int age) const;
    void spend_more(Life& plan, int age) const;
    void leave_less(Life& plan, int) const;
    void cap_rent(Life& plan, int) const;
    void skip_home(Life& plan, int age) const;

private:
    void scale_partner(Life& plan, double times) const;
    std::int64_t planned(const Life& plan, std::size_t index, const char* item) const;
    bool buys_later_than(std::size_t index, int age) const;
    void reprice(Life& plan, std::size_t home, std::int64_t price) const;
    void scale_job(Life& plan, double times) const;
    void rent_for(Life& plan, int age, std::int64_t yearly) const;

    const Facts& facts_;
};

}
