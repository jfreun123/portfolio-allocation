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

class Bets {
public:
    Bets(const Life& given, const Life& life, const Holdings& today)
        : given_(given), life_(life), today_(today), base_(amounts_from(life.base)), now_(*life.current_age) {
        find_jobs();
        find_bets();
    }

    Risks work_out() const {
        std::vector<std::future<Outcome>> alone;
        for (const Bet& bet : bets_) {
            Life plan = given_;
            (this->*bet.go_wrong)(plan);
            alone.push_back(start(std::move(plan)));
        }
        Life plan = given_;
        int age = oldest_age;
        for (const Bet& bet : bets_) {
            if (bet.setback.is_ticked) {
                (this->*bet.go_wrong)(plan);
                age = std::min(age, bet.setback.age);
            }
        }
        std::future<Outcome> together = start(plan);
        std::future<Outcome> with_plan_b = start(add_plan_b(plan, age));

        Risks risks;
        for (std::size_t i = 0; i < bets_.size(); ++i) {
            risks.setbacks.push_back(bets_[i].setback);
            risks.setbacks.back().alone = alone[i].get();
        }
        risks.together = together.get();
        risks.with_plan_b = with_plan_b.get();
        return risks;
    }

private:
    struct Bet {
        Setback setback;
        void (Bets::*go_wrong)(Life&) const;
    };

    static bool is_paid_job(const Decision& decision) { return decision.is_on && decision.is_job && effect(decision, "set:pay") > 0; }
    static Money total(const Decision& decision) { return decision.pay ? decision.pay->check.total : Money{}; }
    int begins(std::size_t index) const { return start_age(life_.decisions[index], now_); }
    bool is_chosen(const char* item) const { return amount_of(base_, item) != 0.0; }
    int years(const char* item) const { return static_cast<int>(amount_of(base_, item)); }
    int best_job_ends_by() const { return std::min(stops_, next_ ? begins(*next_) : stops_); }

    std::future<Outcome> start(Life plan) const {
        return std::async(std::launch::async, outcome, std::move(plan), today_);
    }

    void find_jobs() {
        for (std::size_t i = 0; i < life_.decisions.size(); ++i) {
            const Decision& job = life_.decisions[i];
            if (stops_work(job) && job.is_on && !job.is_waiting) {
                stops_ = std::min(stops_, begins(i));
            }
            if (is_paid_job(job) && !job.is_waiting && total(job) > std::max(life_.pay.check.total, best_ ? total(life_.decisions[*best_]) : Money{})) {
                best_ = i;
            }
        }
        for (std::size_t i = 0; i < life_.decisions.size(); ++i) {
            const bool is_after = is_paid_job(life_.decisions[i]) && begins(i) > (best_ ? begins(*best_) : now_);
            if (i != best_ && is_after && (!next_ || begins(i) < begins(*next_))) {
                next_ = i;
            }
        }
    }

    void find_bets() {
        const bool is_ahead = best_ && begins(*best_) > now_;
        if (is_ahead) {
            add("job_never", best_, std::nullopt, begins(*best_), &Bets::never_comes);
        }
        if (is_ahead && begins(*best_) + years("bad_job_late") < best_job_ends_by()) {
            add("job_late", best_, std::nullopt, begins(*best_), &Bets::comes_late);
        }
        if (best_ && begins(*best_) + years("bad_job_years") < best_job_ends_by()) {
            add("job_short", best_, next_, begins(*best_) + years("bad_job_years"), &Bets::ends_early);
        }
        find_job_loss();
        if (const auto wedding = first_ahead([](const Decision& decision) { return has_partner(decision); })) {
            add("marry_never", wedding, std::nullopt, begins(*wedding), &Bets::never_marry);
        }
        for (std::size_t i = 0; i < life_.decisions.size(); ++i) {
            if (life_.decisions[i].is_on && effect(life_.decisions[i], "partner_comp") > 0) {
                add("partner", i, std::nullopt, begins(i), &Bets::partner_earns_less);
                break;
            }
        }
        if (const auto kids = first_ahead([](const Decision& decision) { return decision.kind == kinds::have_kids; })) {
            add("kids_early", kids, std::nullopt, begins(*kids), &Bets::kids_come_early);
        }
        add("growth", std::nullopt, std::nullopt, now_, &Bets::grow_less);
    }

    void find_job_loss() {
        const auto job = first_ahead(is_paid_job);
        const int lost = now_ + 1;
        if (life_.pay.check.total > Money{} && lost < stops_ && (!job || lost < begins(*job))) {
            add("job_lost", std::nullopt, job, lost, &Bets::lose_job);
        }
    }

    template <typename Test>
    std::optional<std::size_t> first_ahead(Test test) const {
        std::optional<std::size_t> first;
        for (std::size_t i = 0; i < life_.decisions.size(); ++i) {
            const Decision& decision = life_.decisions[i];
            if (decision.is_on && !decision.is_waiting && test(decision) && begins(i) > now_ && (!first || begins(i) < begins(*first))) {
                first = i;
            }
        }
        return first;
    }

    void add(const std::string& bet, std::optional<std::size_t> decision, std::optional<std::size_t> next, int age, void (Bets::*go_wrong)(Life&) const) {
        const auto name = [&](std::optional<std::size_t> index) { return index ? life_.decisions[*index].name : std::string{}; };
        bets_.push_back({.setback = {.bet = bet,
                                     .decision = name(decision),
                                     .next = name(next),
                                     .age = age,
                                     .is_ticked = is_chosen(("wrong_" + bet).c_str())},
                         .go_wrong = go_wrong});
    }

    void never_comes(Life& plan) const { plan.decisions[*best_].is_on = false; }

    void comes_late(Life& plan) const { start_at(plan.decisions[*best_], begins(*best_) + years("bad_job_late")); }

    void ends_early(Life& plan) const {
        const Decision& job = plan.decisions[*best_];
        const bool is_moved = job.from_age && !has_item(job, from_savings_item);
        const int age = (is_moved ? *job.from_age : begins(*best_)) + years("bad_job_years");
        if (!job.is_on || age >= best_job_ends_by()) {
            return;
        }
        if (next_) {
            start_at(plan.decisions[*next_], age);
        } else {
            plan.decisions.push_back(new_job(age, life_.pay.check.total));
        }
    }

    void lose_job(Life& plan) const { plan.decisions.push_back(new_job(now_ + 1, Money{life_.pay.check.total.cents / 2})); }

    void never_marry(Life& plan) const {
        for (std::size_t i = 0; i < life_.decisions.size(); ++i) {
            if (has_partner(life_.decisions[i]) && begins(i) > now_) {
                plan.decisions[i].is_on = false;
            }
        }
    }

    void partner_earns_less(Life& plan) const {
        for (std::size_t i = 0; i < life_.decisions.size(); ++i) {
            for (const char* item : {"partner_comp", "partner_pay"}) {
                const std::int64_t pay = effect(life_.decisions[i], item);
                if (pay > 0) {
                    put_typed(plan.decisions[i].effects, item, std::llround(static_cast<double>(pay) * rate_of(base_, "bad_partner")));
                }
            }
        }
    }

    void kids_come_early(Life& plan) const {
        for (std::size_t i = 0; i < life_.decisions.size(); ++i) {
            if (life_.decisions[i].is_on && life_.decisions[i].kind == kinds::have_kids && begins(i) > now_) {
                start_at(plan.decisions[i], std::max(begins(i) - years("bad_kids_early"), now_));
                return;
            }
        }
    }

    void grow_less(Life& plan) const {
        const auto growth = std::llround(amount_of(base_, "bad_growth"));
        put_typed(plan.base, "growth", growth);
        for (Decision& decision : plan.decisions) {
            if (effect(decision, "set:growth") > growth) {
                put_typed(decision.effects, "set:growth", growth);
            }
        }
    }

    Life add_plan_b(Life plan, int age) const {
        for (std::size_t i = 0; i < life_.decisions.size(); ++i) {
            Decision& decision = plan.decisions[i];
            if (is_chosen("plan_b_leave_less") && has_item(decision, "leave")) {
                put_typed(decision.effects, "leave", std::llround(amount_of(base_, "plan_b_leave")));
            }
            if (is_chosen("plan_b_skip_home") && owns_home(life_.decisions[i]) && begins(i) >= age) {
                decision.is_on = false;
            }
        }
        if (is_chosen("plan_b_spend_less")) {
            Decision less{.name = "Plan B", .kind = "Plan B", .is_on = true, .from_age = age, .is_from_age_typed = true};
            put_typed(less.effects, "spending", std::llround(whole_percent - amount_of(base_, "plan_b_spending")));
            put_typed(less.effects, "add:expense:Rent / owning", 0);
            plan.decisions.push_back(std::move(less));
        }
        return plan;
    }

    const Life& given_;
    const Life& life_;
    const Holdings& today_;
    Amounts base_;
    int now_;
    int stops_ = oldest_age + 1;
    std::optional<std::size_t> best_;
    std::optional<std::size_t> next_;
    std::vector<Bet> bets_;
};

}

Risks risks(const Life& given, const Life& life, const Holdings& today) {
    return Bets{given, life, today}.work_out();
}

}
