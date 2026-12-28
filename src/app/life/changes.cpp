#include "app/life/changes.hpp"

#include "app/life/kids.hpp"
#include "app/life/retire.hpp"
#include "app/life/social_security.hpp"
#include "app/life/templates.hpp"
#include "app/life/timing.hpp"

#include <cmath>

namespace portfolio::app {

namespace {

constexpr const char* care_cost = "add:expense:Long-term care";
constexpr std::int64_t all_of_it = 10'000;

Money total(const Decision& decision) {
    return decision.pay ? decision.pay->check.total : Money{};
}

void start_at(Decision& decision, int age) {
    std::erase_if(decision.effects, [](const LifeValue& value) { return value.item == from_savings_item; });
    decision.from_age = age;
    decision.is_from_age_typed = true;
}

Decision new_job(std::string_view name, int age, Money total) {
    Decision job{.name = std::string{name}, .kind = std::string{kinds::change_jobs}, .is_on = true, .from_age = age, .is_from_age_typed = true};
    put_typed(job.effects, "comp", total.cents);
    put_fallback(job.effects, "set:pay", 0);
    put_fallback(job.effects, "set:retirement", 0);
    return job;
}

Decision event(const std::string& name, int age, const std::string& item, std::int64_t value) {
    Decision happens{.name = name, .kind = name, .is_on = true, .from_age = age, .is_from_age_typed = true};
    put_typed(happens.effects, item, value);
    return happens;
}

}

bool is_paid_job(const Decision& decision) {
    return decision.is_on && decision.is_job && effect(decision, "set:pay") > 0;
}

std::int64_t added_by_kids(const LifeValue& change) {
    const bool is_living_cost = change.item.starts_with(set_expense_prefix) && change.item != set_rent;
    return is_living_cost ? std::max<std::int64_t>(change.value - change.before.value_or(change.value), 0) : 0;
}

Decision spending_change(int age, std::int64_t percent_kept) {
    Decision change{.name = percent_kept < all_of_it ? "Spend less" : "Spend more", .kind = "Plan B", .is_on = true, .from_age = age, .is_from_age_typed = true};
    put_typed(change.effects, "spending", percent_kept);
    put_typed(change.effects, "add:expense:Rent / owning", 0);
    put_typed(change.effects, care_cost, 0);
    return change;
}

Facts::Facts(const Life& plan) : life(plan), base(amounts_from(plan.base)), now(*plan.current_age), retires(last_stop(plan)) {
    for (std::size_t i = 0; i < life.decisions.size(); ++i) {
        const Decision& job = life.decisions[i];
        if (stops_work(job) && job.is_on && !job.is_waiting) {
            stops = std::min(stops, begins(i));
        }
        if (is_paid_job(job) && !job.is_waiting && total(job) > std::max(life.pay.check.total, best ? total(life.decisions[*best]) : Money{})) {
            best = i;
        }
    }
    for (std::size_t i = 0; i < life.decisions.size(); ++i) {
        const bool is_after = is_paid_job(life.decisions[i]) && begins(i) > (best ? begins(*best) : now);
        if (i != best && is_after && (!next || begins(i) < begins(*next))) {
            next = i;
        }
    }
}

int Facts::begins(std::size_t index) const {
    return start_age(life.decisions[index], now);
}

int Facts::begins(const Life& plan, std::size_t index) const {
    const Decision& decision = plan.decisions[index];
    const bool is_settled = decision.from_age && !has_item(decision, from_savings_item);
    return index < life.decisions.size() && !is_settled ? begins(index) : start_age(decision, now);
}

int Facts::best_job_ends_by() const {
    return std::min(stops, next ? begins(*next) : stops);
}

std::int64_t Facts::amount(const std::string& item) const {
    return std::llround(amount_of(base, item));
}

double Facts::rate(const std::string& item) const {
    return rate_of(base, item);
}

int Facts::years(const std::string& item) const {
    return static_cast<int>(amount(item));
}

bool Facts::is_planned(std::size_t index) const {
    return life.decisions[index].is_on && !life.decisions[index].is_waiting;
}

void Changes::never_comes(Life& plan) const {
    plan.decisions[*facts_.best].is_on = false;
}

void Changes::comes_late(Life& plan) const {
    const int age = facts_.begins(*facts_.best) + facts_.years("bad_job_late");
    if (age >= facts_.best_job_ends_by()) {
        plan.decisions[*facts_.best].is_on = false;
    }
    start_at(plan.decisions[*facts_.best], age);
}

void Changes::ends_early(Life& plan) const {
    const Decision& job = plan.decisions[*facts_.best];
    const int age = facts_.begins(plan, *facts_.best) + facts_.years("bad_job_years");
    if (!job.is_on || age >= facts_.best_job_ends_by()) {
        return;
    }
    if (facts_.next) {
        start_at(plan.decisions[*facts_.next], age);
    } else {
        plan.decisions.push_back(new_job("A new job", age, facts_.life.pay.check.total));
    }
}

void Changes::lose_job(Life& plan) const {
    const int age = std::max(facts_.years("bad_lost_age"), facts_.now);
    bool has_moved_on = age >= facts_.stops;
    for (std::size_t i = 0; i < facts_.life.decisions.size(); ++i) {
        has_moved_on = has_moved_on || (plan.decisions[i].is_on && is_paid_job(facts_.life.decisions[i]) && facts_.begins(plan, i) <= age);
    }
    if (!has_moved_on) {
        plan.decisions.push_back(new_job("You lose your job", age, Money{facts_.amount("bad_lost_pay")}));
    }
}

void Changes::is_replaced(Life& plan) const {
    const int age = std::max(facts_.years("bad_ai_age"), facts_.now);
    if (age >= facts_.stops) {
        return;
    }
    for (std::size_t i = 0; i < plan.decisions.size(); ++i) {
        const bool is_paid = i >= facts_.life.decisions.size() || is_paid_job(facts_.life.decisions[i]);
        if (is_paid && facts_.begins(plan, i) >= age) {
            plan.decisions[i].is_on = false;
        }
    }
    plan.decisions.push_back(new_job(replaced_job, age, Money{facts_.amount("bad_ai_pay")}));
}

void Changes::never_marry(Life& plan) const {
    for (std::size_t i = 0; i < facts_.life.decisions.size(); ++i) {
        if (has_partner(facts_.life.decisions[i]) && facts_.begins(i) > facts_.now) {
            plan.decisions[i].is_on = false;
        }
    }
}

void Changes::partner_earns_less(Life& plan) const {
    scale_partner(plan, facts_.rate("bad_partner"));
}

void Changes::partner_earns_more(Life& plan) const {
    scale_partner(plan, 1.0 + facts_.rate("good_partner"));
}

void Changes::scale_partner(Life& plan, double times) const {
    for (std::size_t i = 0; i < facts_.life.decisions.size(); ++i) {
        for (const char* item : {"partner_comp", "partner_pay", "partner_savings"}) {
            const std::int64_t pay = effect(facts_.life.decisions[i], item);
            if (pay > 0) {
                put_typed(plan.decisions[i].effects, item, std::llround(static_cast<double>(pay) * times));
            }
        }
    }
}

void Changes::kids_come_early(Life& plan) const {
    for (std::size_t i = 0; i < facts_.life.decisions.size(); ++i) {
        if (facts_.life.decisions[i].is_on && facts_.life.decisions[i].kind == kinds::have_kids && facts_.begins(i) > facts_.now) {
            start_at(plan.decisions[i], std::max(facts_.begins(i) - facts_.years("bad_kids_early"), facts_.now));
            return;
        }
    }
}

void Changes::grow_less(Life& plan) const {
    const auto growth = facts_.amount("bad_growth");
    put_typed(plan.base, "growth", growth);
    for (Decision& decision : plan.decisions) {
        if (effect(decision, "set:growth") > growth) {
            put_typed(decision.effects, "set:growth", growth);
        }
    }
}

void Changes::kids_cost_more(Life& plan) const {
    const double times = 1.0 + facts_.rate("bad_kids_cost");
    for (std::size_t i = 0; i < facts_.life.decisions.size(); ++i) {
        for (const KidCost& cost : kid_costs) {
            const std::string item{cost.item};
            const std::int64_t yearly = effect(facts_.life.decisions[i], item);
            if (yearly > 0) {
                put_typed(plan.decisions[i].effects, item, std::llround(static_cast<double>(yearly) * times));
            }
        }
        if (facts_.life.decisions[i].kind != kinds::have_kids) {
            continue;
        }
        for (const LifeValue& change : facts_.life.decisions[i].effects) {
            const std::int64_t added = added_by_kids(change);
            if (added > 0) {
                put_typed(plan.decisions[i].effects, change.item, change.value + std::llround(static_cast<double>(added) * (times - 1.0)));
            }
        }
    }
}

std::int64_t Changes::planned(const Life& plan, std::size_t index, const char* item) const {
    const LifeValue* changed = find_value(plan.decisions[index].effects, item);
    return changed != nullptr && changed->is_typed ? changed->value : effect(facts_.life.decisions[index], item);
}

void Changes::get_sick(Life& plan) const {
    plan.decisions.push_back(event("A health problem", std::max(facts_.years("bad_health_age"), facts_.now), "one_off", -facts_.amount("bad_health_cost")));
}

void Changes::help_a_parent(Life& plan) const {
    plan.decisions.push_back(event("A parent needs care", std::max(facts_.years("bad_parent_age"), facts_.now), "one_off", -facts_.amount("bad_parent_cost")));
}

void Changes::need_care(Life& plan) const {
    if (facts_.years("bad_care_years") > 0) {
        Decision care = event("You need care", std::max(facts_.years("bad_care_age"), facts_.now), care_cost, facts_.amount("bad_care_cost"));
        care.for_years = facts_.years("bad_care_years");
        plan.decisions.push_back(std::move(care));
    }
}

void Changes::stay_flat(Life& plan) const {
    if (facts_.years("bad_flat_years") > 0) {
        Decision flat = event("Investments stay flat", facts_.now, "set:growth", 0);
        flat.for_years = facts_.years("bad_flat_years");
        plan.decisions.push_back(std::move(flat));
    }
}

void Changes::earn_on_the_side(Life& plan) const {
    if (facts_.years("good_side_until") > facts_.now) {
        Decision side = event("A side business", facts_.now, "add:pay", facts_.amount("good_side_pay"));
        side.until_age = facts_.years("good_side_until");
        plan.decisions.push_back(std::move(side));
    }
}

void Changes::divorce(Life& plan) const {
    const int age = std::max(facts_.years("bad_divorce_age"), facts_.now);
    bool is_married = false;
    for (std::size_t i = 0; i < facts_.life.decisions.size(); ++i) {
        Decision& marriage = plan.decisions[i];
        if (marriage.is_on && has_partner(facts_.life.decisions[i]) && facts_.begins(plan, i) < age) {
            marriage.for_years.reset();
            marriage.until_decision.clear();
            marriage.until_age = age;
            is_married = true;
        }
    }
    if (is_married) {
        plan.decisions.push_back(event("You divorce", age, "market_drop", facts_.amount("bad_divorce_share")));
    }
}

void Changes::partner_stops(Life& plan) const {
    for (std::size_t i = 0; i < facts_.life.decisions.size(); ++i) {
        const std::int64_t until = effect(facts_.life.decisions[i], "partner_until", oldest_age);
        if (has_partner(facts_.life.decisions[i]) || has_item(facts_.life.decisions[i], "partner_pay")) {
            put_typed(plan.decisions[i].effects, "partner_until", std::min<std::int64_t>(until, facts_.years("bad_partner_stops")));
        }
    }
}

void Changes::partner_works_longer(Life& plan, int) const {
    for (std::size_t i = 0; i < facts_.life.decisions.size(); ++i) {
        const std::int64_t until = effect(facts_.life.decisions[i], "partner_until");
        if (until > 0 && planned(plan, i, "partner_until") >= until) {
            put_typed(plan.decisions[i].effects, "partner_until", std::max<std::int64_t>(until, facts_.years("plan_b_partner_until")));
        }
    }
}

void Changes::retire_at(Life& plan, int) const {
    if (!facts_.retires) {
        return;
    }
    const int planned_age = facts_.begins(*facts_.retires);
    int first = facts_.now;
    int last = oldest_age;
    for (std::size_t i = 0; i < plan.decisions.size(); ++i) {
        if (i == *facts_.retires || !plan.decisions[i].is_on || plan.decisions[i].is_waiting || !sets_pay(plan.decisions[i])) {
            continue;
        }
        const int begins = facts_.begins(plan, i);
        (begins <= planned_age ? first : last) = begins <= planned_age ? std::max(first, begins) : std::min(last, begins);
    }
    start_at(plan.decisions[*facts_.retires], std::clamp(facts_.years("plan_b_retire_age"), first, last));
}

bool Changes::buys_later_than(std::size_t index, int age) const {
    const Decision& home = facts_.life.decisions[index];
    return home.is_on && !home.is_waiting && owns_home(home) && facts_.begins(index) >= std::max(age, facts_.now + 1);
}

void Changes::buy_earlier(Life& plan, int age) const {
    for (std::size_t i = 0; i < facts_.life.decisions.size(); ++i) {
        if (buys_later_than(i, age)) {
            start_at(plan.decisions[i], std::max(facts_.begins(i) - facts_.years("plan_b_home_early"), facts_.now));
        }
    }
}

void Changes::buy_later(Life& plan, int age) const {
    for (std::size_t i = 0; i < facts_.life.decisions.size(); ++i) {
        if (buys_later_than(i, age)) {
            start_at(plan.decisions[i], std::min(facts_.begins(i) + facts_.years("plan_b_home_wait"), oldest_age));
        }
    }
}

void Changes::buy_cheaper(Life& plan, int age) const {
    for (std::size_t i = 0; i < facts_.life.decisions.size(); ++i) {
        if (buys_later_than(i, age)) {
            reprice(plan, i, facts_.amount("plan_b_home_price"));
        }
    }
}

void Changes::reprice(Life& plan, std::size_t home, std::int64_t price) const {
    std::vector<LifeValue>& effects = plan.decisions[home].effects;
    const auto before = static_cast<double>(planned(plan, home, "asset_price"));
    const LifeValue* fees = find_value(effects, set_rent);
    if (fees != nullptr && fees->is_typed && before > 0.0) {
        put_typed(effects, std::string{set_rent}, std::llround(static_cast<double>(fees->value) * static_cast<double>(price) / before));
    }
    put_typed(effects, "asset_price", price);
}

void Changes::home_costs_more(Life& plan) const {
    for (std::size_t i = 0; i < facts_.life.decisions.size(); ++i) {
        if (buys_later_than(i, facts_.now)) {
            const auto price = static_cast<double>(effect(facts_.life.decisions[i], "asset_price"));
            reprice(plan, i, std::llround(price * (1.0 + facts_.rate("bad_home_cost"))));
        }
    }
}

void Changes::family_helps(Life& plan) const {
    for (std::size_t i = 0; i < facts_.life.decisions.size(); ++i) {
        if (buys_later_than(i, facts_.now)) {
            put_typed(plan.decisions[i].effects, "asset_help", effect(facts_.life.decisions[i], "asset_help") + facts_.amount("good_home_help"));
            return;
        }
    }
}

void Changes::college_costs_less(Life& plan) const {
    for (std::size_t i = 0; i < facts_.life.decisions.size(); ++i) {
        const auto college = static_cast<double>(planned(plan, i, "kids_college"));
        if (college > 0.0) {
            put_typed(plan.decisions[i].effects, "kids_college", std::llround(college * (1.0 - facts_.rate("good_college"))));
        }
    }
}

void Changes::comes_early(Life& plan) const {
    start_at(plan.decisions[*facts_.best], std::max(facts_.begins(*facts_.best) - facts_.years("good_job_early"), facts_.now));
}

void Changes::creep_more(Life& plan) const {
    put_typed(plan.base, "creep", facts_.amount("bad_creep"));
}

void Changes::creep_less(Life& plan) const {
    put_typed(plan.base, "creep", facts_.amount("good_creep"));
}

void Changes::job_pays_less(Life& plan) const {
    scale_job(plan, 1.0 - facts_.rate("bad_job_pay"));
}

void Changes::job_pays_more(Life& plan) const {
    scale_job(plan, 1.0 + facts_.rate("good_job_pay"));
}

void Changes::scale_job(Life& plan, double times) const {
    std::vector<LifeValue>& effects = plan.decisions[*facts_.best].effects;
    for (LifeValue& value : effects) {
        value.is_typed = value.is_typed && value.item != "set:pay";
    }
    const auto pay = static_cast<double>(total(facts_.life.decisions[*facts_.best]).cents);
    put_typed(effects, "comp", std::llround(pay * times));
}

void Changes::get_windfall(Life& plan) const {
    plan.decisions.push_back(event("A windfall", std::max(facts_.years("good_windfall_age"), facts_.now), "one_off", facts_.amount("good_windfall")));
}

void Changes::grow_more(Life& plan) const {
    put_typed(plan.base, "growth", facts_.amount("good_growth"));
}

void Changes::prices_rise_less(Life& plan) const {
    put_typed(plan.base, "raise", facts_.amount("good_inflation"));
}

void Changes::market_falls(Life& plan) const {
    put_typed(plan.decisions[*facts_.retires].effects, "market_drop", facts_.amount("crash"));
}

void Changes::prices_rise(Life& plan) const {
    put_typed(plan.base, "raise", facts_.amount("bad_inflation"));
}

void Changes::no_benefits(Life& plan) const {
    for (std::size_t i = 0; i < facts_.life.decisions.size(); ++i) {
        plan.decisions[i].is_on = plan.decisions[i].is_on && !is_social_security(facts_.life.decisions[i]);
    }
}

void Changes::spend_less(Life& plan, int age) const {
    plan.decisions.push_back(spending_change(age, all_of_it - facts_.amount("plan_b_spending")));
}

void Changes::spend_more(Life& plan, int age) const {
    plan.decisions.push_back(spending_change(age, all_of_it + facts_.amount("plan_b_spending_more")));
}

void Changes::leave_less(Life& plan, int) const {
    for (Decision& decision : plan.decisions) {
        if (has_item(decision, "leave")) {
            put_typed(decision.effects, "leave", facts_.amount("plan_b_leave"));
        }
    }
}

void Changes::skip_home(Life& plan, int age) const {
    std::optional<int> moves_in;
    for (std::size_t i = 0; i < facts_.life.decisions.size(); ++i) {
        const Decision& home = facts_.life.decisions[i];
        if (home.is_on && !home.is_waiting && owns_home(home) && facts_.begins(i) >= age) {
            plan.decisions[i].is_on = false;
            moves_in = std::min(moves_in.value_or(oldest_age), facts_.begins(i));
        }
    }
    const LifeValue* rent = find_value(facts_.life.base, "plan_b_rent");
    if (moves_in && rent != nullptr && rent->is_typed) {
        rent_for(plan, *moves_in, rent->value);
    }
}

void Changes::cap_rent(Life& plan, int) const {
    const std::vector<Decision>& decisions = facts_.life.decisions;
    if (std::any_of(decisions.begin(), decisions.end(), [](const Decision& decision) { return decision.is_on && !decision.is_waiting && owns_home(decision); })) {
        return;
    }
    const std::int64_t most = facts_.amount("plan_b_rent");
    const std::string now{"expense:Rent / owning"};
    if (facts_.amount(now) > most) {
        put_typed(plan.base, now, most);
    }
    const std::string later{set_rent};
    for (std::size_t i = 0; i < decisions.size(); ++i) {
        if (effect(decisions[i], later) > most) {
            put_typed(plan.decisions[i].effects, later, most);
        }
    }
}

void Changes::rent_for(Life& plan, int age, std::int64_t yearly) const {
    const std::string item{set_rent};
    for (std::size_t i = 0; i < facts_.life.decisions.size(); ++i) {
        if (facts_.begins(i) >= age && has_item(facts_.life.decisions[i], item)) {
            put_typed(plan.decisions[i].effects, item, yearly);
        }
    }
    Decision rental{.name = "Rent instead of buying", .kind = "Plan B", .is_on = true, .from_age = age, .is_from_age_typed = true};
    put_typed(rental.effects, item, yearly);
    plan.decisions.push_back(std::move(rental));
}

}
