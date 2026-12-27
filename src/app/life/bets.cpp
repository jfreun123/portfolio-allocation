#include "app/life/bets.hpp"

#include "app/life/defaults.hpp"
#include "app/life/items.hpp"
#include "app/life/retire.hpp"
#include "app/life/templates.hpp"
#include "app/life/timing.hpp"

#include <algorithm>
#include <cmath>
#include <future>

namespace portfolio::app {

namespace {

struct Outcome {
    std::optional<int> runs_out;
    std::optional<int> earliest;
};

std::optional<int> earliest_to_stop(Path path, Savings start) {
    path.base["end_age"] = std::max(path.last_age(), long_life);
    const auto last = std::find_if(path.decisions.rbegin(), path.decisions.rend(), [](const Decision* decision) { return stops_work(*decision); });
    if (last == path.decisions.rend()) {
        return std::nullopt;
    }
    return earliest_age(path, static_cast<std::size_t>(path.decisions.rend() - last - 1), start, 0);
}

Outcome outcome(Life life, const Holdings& today) {
    fill_base(life, today);
    const Savings start = savings_today(today, life);
    settle_starts(life, start);
    const Path path = lay_out(life);
    return {.runs_out = walk_with_benefits(path, start).runs_out, .earliest = earliest_to_stop(path, start)};
}

void start_at(Decision& decision, int age) {
    std::erase_if(decision.effects, [](const LifeValue& value) { return value.item == from_savings_item; });
    decision.from_age = age;
    decision.is_from_age_typed = true;
}

Decision new_job(int age, Money total) {
    Decision job{.name = "A new job", .kind = std::string{kinds::change_jobs}, .is_on = true, .from_age = age, .is_from_age_typed = true};
    put_typed(job.effects, "comp", total.cents);
    put_fallback(job.effects, "set:pay", 0);
    put_fallback(job.effects, "set:retirement", 0);
    return job;
}

struct Pending {
    Setback setback;
    std::future<Outcome> worse;
    std::future<Outcome> saved;

    Setback finish() {
        const Outcome without_help = worse.get();
        const Outcome with_help = saved.get();
        setback.runs_out = without_help.runs_out;
        setback.earliest = without_help.earliest;
        setback.plan_b_runs_out = with_help.runs_out;
        setback.plan_b_earliest = with_help.earliest;
        return std::move(setback);
    }
};

class Bets {
public:
    Bets(const Life& given, const Life& life, const Holdings& today)
        : given_(given), life_(life), today_(today), base_(amounts_from(life.base)), now_(*life.current_age) {
        for (std::size_t i = 0; i < life.decisions.size(); ++i) {
            const Decision& job = life.decisions[i];
            if (stops_work(job) && job.is_on && !job.is_waiting) {
                stops_ = std::min(stops_, start_age(job, now_));
            }
            if (is_paid_job(job) && !job.is_waiting && total(job) > std::max(life.pay.check.total, best_ ? total(life.decisions[*best_]) : Money{})) {
                best_ = i;
            }
        }
        for (std::size_t i = 0; i < life.decisions.size(); ++i) {
            const bool is_after = is_paid_job(life.decisions[i]) && begins(i) > (best_ ? begins(*best_) : now_);
            if (i != best_ && is_after && (!next_ || begins(i) < begins(*next_))) {
                next_ = i;
            }
        }
    }

    std::vector<Setback> all() {
        never_happens();
        comes_late();
        ends_early();
        lose_job();
        never_marry();
        partner_earns_less();
        kids_come_early();
        grow_less();
        std::vector<Setback> done;
        for (Pending& pending : found_) {
            done.push_back(pending.finish());
        }
        return done;
    }

private:
    static bool is_paid_job(const Decision& decision) { return decision.is_on && decision.is_job && effect(decision, "set:pay") > 0; }
    static Money total(const Decision& decision) { return decision.pay ? decision.pay->check.total : Money{}; }
    int begins(std::size_t index) const { return start_age(life_.decisions[index], now_); }
    std::string name(const std::optional<std::size_t>& index) const { return index ? life_.decisions[*index].name : std::string{}; }

    Life with_plan_b(Life plan, int age) const {
        Decision less{.name = "Plan B", .kind = "Plan B", .is_on = true, .from_age = age, .is_from_age_typed = true};
        put_typed(less.effects, "spending", std::llround(whole_percent - amount_of(base_, "plan_b_spending")));
        put_typed(less.effects, "add:expense:Rent / owning", 0);
        for (Decision& decision : plan.decisions) {
            if (has_item(decision, "leave")) {
                put_typed(decision.effects, "leave", std::llround(amount_of(base_, "plan_b_leave")));
            }
        }
        for (std::size_t i = 0; i < life_.decisions.size() && amount_of(base_, "plan_b_skip_home") != 0.0; ++i) {
            const bool is_bought = begins(i) < age;
            plan.decisions[i].is_on = plan.decisions[i].is_on && (is_bought || !owns_home(life_.decisions[i]));
        }
        plan.decisions.push_back(std::move(less));
        return plan;
    }

    void add(std::string bet, const std::optional<std::size_t>& decision, const std::optional<std::size_t>& next, int age, const Life& plan) {
        found_.push_back({.setback = {.bet = std::move(bet), .decision = name(decision), .next = name(next), .age = age},
                          .worse = std::async(std::launch::async, outcome, plan, today_),
                          .saved = std::async(std::launch::async, outcome, with_plan_b(plan, age), today_)});
    }

    void never_happens() {
        if (!best_ || begins(*best_) <= now_) {
            return;
        }
        Life plan = given_;
        plan.decisions[*best_].is_on = false;
        add("job_never", best_, std::nullopt, begins(*best_), plan);
    }

    void comes_late() {
        if (!best_ || begins(*best_) <= now_) {
            return;
        }
        const int age = begins(*best_) + static_cast<int>(amount_of(base_, "bad_job_late"));
        if (age >= std::min(stops_, next_ ? begins(*next_) : stops_)) {
            return;
        }
        Life plan = given_;
        start_at(plan.decisions[*best_], age);
        add("job_late", best_, std::nullopt, begins(*best_), plan);
    }

    void kids_come_early() {
        for (std::size_t i = 0; i < life_.decisions.size(); ++i) {
            const Decision& kids = life_.decisions[i];
            if (kids.is_on && kids.kind == kinds::have_kids && begins(i) > now_) {
                Life plan = given_;
                start_at(plan.decisions[i], std::max(begins(i) - static_cast<int>(amount_of(base_, "bad_kids_early")), now_));
                add("kids_early", i, std::nullopt, begins(i), plan);
                return;
            }
        }
    }

    void ends_early() {
        if (!best_) {
            return;
        }
        const int age = begins(*best_) + static_cast<int>(amount_of(base_, "bad_job_years"));
        if (age >= std::min(stops_, next_ ? begins(*next_) : stops_)) {
            return;
        }
        Life plan = given_;
        move_on(plan, age, life_.pay.check.total);
        add("job_short", best_, next_, age, plan);
    }

    void lose_job() {
        const int age = now_ + 1;
        if (life_.pay.check.total <= Money{} || age >= stops_) {
            return;
        }
        Life plan = given_;
        for (std::size_t i = 0; i < plan.decisions.size(); ++i) {
            if (is_paid_job(life_.decisions[i]) && begins(i) > now_) {
                plan.decisions[i].is_on = false;
            }
        }
        move_on(plan, age, Money{life_.pay.check.total.cents / 2});
        add("job_lost", std::nullopt, next_, age, plan);
    }

    void grow_less() {
        const auto growth = std::llround(amount_of(base_, "bad_growth"));
        Life plan = given_;
        put_typed(plan.base, "growth", growth);
        for (Decision& decision : plan.decisions) {
            if (effect(decision, "set:growth") > growth) {
                put_typed(decision.effects, "set:growth", growth);
            }
        }
        add("growth", std::nullopt, std::nullopt, now_, plan);
    }

    void never_marry() {
        Life plan = given_;
        std::optional<std::size_t> first;
        for (std::size_t i = 0; i < plan.decisions.size(); ++i) {
            const Decision& decision = life_.decisions[i];
            if (decision.is_on && has_partner(decision) && begins(i) > now_) {
                plan.decisions[i].is_on = false;
                first = !first || begins(i) < begins(*first) ? std::optional{i} : first;
            }
        }
        if (first) {
            add("marry_never", first, std::nullopt, begins(*first), plan);
        }
    }

    void partner_earns_less() {
        Life plan = given_;
        std::optional<std::size_t> marriage;
        for (std::size_t i = 0; i < plan.decisions.size(); ++i) {
            for (const char* item : {"partner_comp", "partner_pay"}) {
                const std::int64_t pay = effect(life_.decisions[i], item);
                if (pay > 0) {
                    put_typed(plan.decisions[i].effects, item, std::llround(static_cast<double>(pay) * rate_of(base_, "bad_partner")));
                }
            }
            const bool earns = life_.decisions[i].is_on && effect(life_.decisions[i], "partner_comp") > 0;
            marriage = earns && !marriage ? std::optional{i} : marriage;
        }
        if (marriage) {
            add("partner", marriage, std::nullopt, begins(*marriage), plan);
        }
    }

    void move_on(Life& plan, int age, Money otherwise) const {
        if (!next_) {
            plan.decisions.push_back(new_job(age, otherwise));
            return;
        }
        plan.decisions[*next_].is_on = true;
        start_at(plan.decisions[*next_], age);
    }

    const Life& given_;
    const Life& life_;
    const Holdings& today_;
    Amounts base_;
    int now_;
    int stops_ = oldest_age + 1;
    std::optional<std::size_t> best_;
    std::optional<std::size_t> next_;
    std::vector<Pending> found_;
};

}

std::vector<Setback> setbacks(const Life& given, const Life& life, const Holdings& today) {
    return Bets{given, life, today}.all();
}

}
