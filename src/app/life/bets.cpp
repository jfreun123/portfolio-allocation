#include "app/life/bets.hpp"

#include "app/life/defaults.hpp"
#include "app/life/items.hpp"
#include "app/life/kids.hpp"
#include "app/life/retire.hpp"
#include "app/life/social_security.hpp"
#include "app/life/templates.hpp"
#include "app/life/timing.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <future>
#include <numeric>

namespace portfolio::app {

namespace {

constexpr int most_spending_cut = 90;
constexpr std::string_view replaced_job = "AI takes your job";
constexpr const char* care_cost = "add:expense:Long-term care";

std::optional<int> earliest_to_stop(Life life, Savings start) {
    const auto replaced = std::find_if(life.decisions.begin(), life.decisions.end(), [](const Decision& decision) { return decision.is_on && decision.name == replaced_job; });
    if (replaced != life.decisions.end()) {
        const int replaced_at = start_age(*replaced, *life.current_age);
        Life before = life;
        before.decisions[static_cast<std::size_t>(replaced - life.decisions.begin())].is_on = false;
        const std::optional<int> earliest = earliest_to_stop(std::move(before), start);
        if (earliest && *earliest <= replaced_at) {
            return earliest;
        }
    }
    const std::optional<std::size_t> last = last_stop(life);
    return last ? earliest_age(std::move(life), *last, start) : std::nullopt;
}

Outcome outcome(Life life, const Holdings& today) {
    fill_base(life, today);
    const Savings start = savings_today(today, life);
    settle_starts(life, start);
    const Path path = lay_out(life);
    const std::optional<int> runs_out = walk_with_benefits(path, start).runs_out;
    return {.runs_out = runs_out, .earliest = earliest_to_stop(std::move(life), start)};
}

struct Trace {
    std::vector<std::pair<Money, Money>> years;
    std::int64_t wanted = 0;

    bool operator==(const Trace&) const = default;
};

Trace trace(Life life, const Holdings& today) {
    fill_base(life, today);
    const Savings start = savings_today(today, life);
    settle_starts(life, start);
    const Path path = lay_out(life);
    Trace found{.wanted = wanted_at_end(path)};
    for (const LifeYear& year : walk_with_benefits(path, start).years) {
        found.years.emplace_back(year.net_worth_today, year.assets_today);
    }
    return found;
}

constexpr std::pair<std::string_view, std::string_view> opposites[] = {
    {"wrong_creep", "right_creep_less"},      {"wrong_growth", "right_growth_more"}, {"wrong_inflation", "right_inflation_less"},
    {"wrong_partner", "right_partner_more"},  {"wrong_job_less", "right_job_more"},  {"wrong_job_late", "right_job_early"},
    {"plan_b_spend_less", "plan_b_spend_more"}, {"plan_b_early_home", "plan_b_wait_home"},
};

Story tell(Life life, const Holdings& today) {
    fill_base(life, today);
    settle_starts(life, savings_today(today, life));
    const Path path = lay_out(life);
    Story story{.pay = {{path.current_age, life.pay.check.total}}};
    story.growth = std::llround(amount_of(path.base, "growth"));
    story.raise = std::llround(amount_of(path.base, "raise"));
    for (const Decision* decision : path.decisions) {
        const int age = path.start(*decision);
        if (decision->is_job) {
            const Money total = decision->pay && !stops_work(*decision) ? decision->pay->check.total : Money{};
            if (story.pay.back().age == age) {
                story.pay.pop_back();
            }
            story.pay.push_back({age, total});
        }
        if (has_partner(*decision) && !story.married) {
            story.married = age;
            story.partner_pay = Money{effect(*decision, "partner_comp")};
            const std::int64_t until = effect(*decision, "partner_until");
            story.partner_until = until > age ? std::optional{static_cast<int>(until)} : std::nullopt;
        }
        if (decision->kind == kinds::have_kids && !story.first_kid) {
            story.first_kid = age;
        }
    }
    return story;
}

Decision spending_change(int age, std::int64_t percent_kept) {
    Decision change{.name = percent_kept < 10'000 ? "Spend less" : "Spend more", .kind = "Plan B", .is_on = true, .from_age = age, .is_from_age_typed = true};
    put_typed(change.effects, "spending", percent_kept);
    put_typed(change.effects, "add:expense:Rent / owning", 0);
    put_typed(change.effects, care_cost, 0);
    return change;
}

std::optional<int> room_to_spend(Life life, int age, const Holdings& today) {
    fill_base(life, today);
    const Savings start = savings_today(today, life);
    settle_starts(life, start);
    Path path = lay_out(life);
    path.base["end_age"] = std::max(path.last_age(), long_life);
    Decision change;
    const auto spot = std::find_if(path.decisions.begin(), path.decisions.end(), [&](const Decision* decision) { return path.start(*decision) > age; });
    path.decisions.insert(spot, &change);
    const auto works = [&](int percent) {
        change = spending_change(age, (100 + percent) * 100);
        return lasts(path, start);
    };
    int fits = -most_spending_cut;
    int too_much = most_spending_rise + 1;
    if (!works(fits)) {
        return std::nullopt;
    }
    while (too_much - fits > 1) {
        const int middle = std::midpoint(fits, too_much);
        (works(middle) ? fits : too_much) = middle;
    }
    return fits;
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
        bool is_ticked = false;
        for (const Bet& bet : bets_) {
            if (bet.setback.is_ticked) {
                (this->*bet.go_wrong)(plan);
                age = std::min(age, bet.setback.age);
                is_ticked = true;
            }
        }
        std::future<Outcome> together = start(plan);
        age = is_ticked ? age : now_;
        std::vector<std::future<Outcome>> fixed;
        for (const Fix& fix : fixes) {
            Life changed = plan;
            (this->*fix.apply)(changed, age);
            fixed.push_back(start(std::move(changed)));
        }
        bool is_changed = is_ticked;
        for (const Fix& fix : fixes) {
            if (is_chosen(fix.item)) {
                (this->*fix.apply)(plan, age);
                is_changed = true;
            }
        }
        std::future<Story> story = std::async(std::launch::async, tell, plan, today_);
        std::future<Outcome> with_plan_b = start(plan);
        std::future<std::optional<int>> room = std::async(std::launch::async, room_to_spend, plan, age, today_);
        const std::vector<Standing> standings = find_standings();

        Risks risks;
        risks.as_ticked = is_changed ? std::make_shared<Life>(std::move(plan)) : nullptr;
        for (std::size_t i = 0; i < bets_.size(); ++i) {
            risks.setbacks.push_back(bets_[i].setback);
            risks.setbacks.back().alone = alone[i].get();
            risks.setbacks.back().standing = standings[i];
        }
        for (std::size_t i = 0; i < fixed.size(); ++i) {
            risks.fixes.push_back({.item = fixes[i].item, .alone = fixed[i].get(), .standing = standings[bets_.size() + i]});
        }
        risks.together = together.get();
        risks.story = story.get();
        risks.room = retires_ ? room.get() : std::nullopt;
        risks.with_plan_b = with_plan_b.get();
        return risks;
    }

private:
    struct Bet {
        Setback setback;
        void (Bets::*go_wrong)(Life&) const;
    };

    struct Fix {
        const char* item;
        void (Bets::*apply)(Life&, int age) const;
    };

    static const std::array<Fix, 8> fixes;

    using Ticks = std::vector<bool>;

    std::string item_at(std::size_t place) const {
        if (place >= bets_.size()) {
            return fixes[place - bets_.size()].item;
        }
        const Setback& setback = bets_[place].setback;
        return (setback.is_good ? "right_" : "wrong_") + setback.bet;
    }

    std::optional<std::size_t> opposite_of(std::size_t place) const {
        const std::string item = item_at(place);
        for (const auto& [one, other] : opposites) {
            if (item != one && item != other) {
                continue;
            }
            for (std::size_t i = 0; i < bets_.size() + fixes.size(); ++i) {
                if (item_at(i) == (item == one ? other : one)) {
                    return i;
                }
            }
        }
        return std::nullopt;
    }

    Trace trace_of(const Ticks& ticks) const {
        Life plan = given_;
        std::optional<int> since;
        for (std::size_t i = 0; i < bets_.size(); ++i) {
            if (ticks[i]) {
                (this->*bets_[i].go_wrong)(plan);
                since = std::min(since.value_or(oldest_age), bets_[i].setback.age);
            }
        }
        for (std::size_t i = 0; i < fixes.size(); ++i) {
            if (ticks[bets_.size() + i]) {
                (this->*fixes[i].apply)(plan, since.value_or(now_));
            }
        }
        return trace(std::move(plan), today_);
    }

    bool changes_anything(Ticks ticks, std::size_t place) const {
        ticks[place] = false;
        const Trace without = trace_of(ticks);
        ticks[place] = true;
        return trace_of(ticks) != without;
    }

    Standing standing_of(std::size_t place, Ticks ticks) const {
        Standing standing;
        if (const std::optional<std::size_t> opposite = opposite_of(place)) {
            standing.opposite = item_at(*opposite);
            ticks[*opposite] = ticks[*opposite] && ticks[place];
        }
        standing.is_moot = !changes_anything(ticks, place);
        if (!standing.is_moot) {
            return standing;
        }
        const Ticks none(ticks.size(), false);
        const bool works_alone = changes_anything(none, place);
        for (std::size_t other = 0; other < ticks.size(); ++other) {
            if (!ticks[other] || other == place) {
                continue;
            }
            Ticks freed = ticks;
            freed[other] = false;
            Ticks only = none;
            only[other] = true;
            if (changes_anything(freed, place) || (works_alone && !changes_anything(only, place))) {
                standing.blocked_by = item_at(other);
                break;
            }
        }
        return standing;
    }

    std::vector<Standing> find_standings() const {
        const std::size_t count = bets_.size() + fixes.size();
        std::vector<Standing> found(count);
        Ticks ticks(count, false);
        for (std::size_t i = 0; i < count; ++i) {
            ticks[i] = i < bets_.size() ? bets_[i].setback.is_ticked : is_chosen(item_at(i).c_str());
        }
        const Ticks chosen = ticks;
        for (std::size_t i = 0; i < count; ++i) {
            if (chosen[i]) {
                found[i] = standing_of(i, ticks);
                ticks[i] = !found[i].is_moot;
            }
        }
        std::vector<std::pair<std::size_t, std::future<Standing>>> others;
        for (std::size_t i = 0; i < count; ++i) {
            if (!chosen[i]) {
                others.emplace_back(i, std::async(std::launch::async, [this, i, ticks] { return standing_of(i, ticks); }));
            }
        }
        for (auto& [place, standing] : others) {
            found[place] = standing.get();
        }
        return found;
    }

    static bool is_paid_job(const Decision& decision) { return decision.is_on && decision.is_job && effect(decision, "set:pay") > 0; }
    static Money total(const Decision& decision) { return decision.pay ? decision.pay->check.total : Money{}; }
    int begins(std::size_t index) const { return start_age(life_.decisions[index], now_); }
    int begins(const Life& plan, std::size_t index) const {
        const Decision& decision = plan.decisions[index];
        const bool is_settled = decision.from_age && !has_item(decision, from_savings_item);
        return index < life_.decisions.size() && !is_settled ? begins(index) : start_age(decision, now_);
    }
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
        if (is_ahead) {
            add("job_late", best_, std::nullopt, begins(*best_), &Bets::comes_late);
        }
        if (best_) {
            add("job_short", best_, next_, begins(*best_) + years("bad_job_years"), &Bets::ends_early);
        }
        if (best_) {
            add("job_less", best_, std::nullopt, begins(*best_), &Bets::job_pays_less);
        }
        find_job_loss();
        if (life_.pay.check.total > Money{} || best_) {
            add("job_replaced", std::nullopt, std::nullopt, std::max(years("bad_ai_age"), now_), &Bets::is_replaced);
        }
        if (const auto wedding = first_ahead([](const Decision& decision) { return has_partner(decision); })) {
            add("marry_never", wedding, std::nullopt, begins(*wedding), &Bets::never_marry);
        }
        if (const auto wedding = first_ahead([](const Decision& decision) { return has_partner(decision); })) {
            add("divorce", wedding, std::nullopt, std::max(years("bad_divorce_age"), now_), &Bets::divorce);
        }
        if (const auto partner = earning_partner()) {
            add("partner", partner, std::nullopt, begins(*partner), &Bets::partner_earns_less);
            if (years("bad_partner_stops") > 0) {
                add("partner_stops", partner, std::nullopt, std::max(years("bad_partner_stops"), now_), &Bets::partner_stops);
            }
        }
        if (const auto kids = first_ahead([](const Decision& decision) { return decision.kind == kinds::have_kids; })) {
            add("kids_early", kids, std::nullopt, begins(*kids), &Bets::kids_come_early);
        }
        find_kids_cost();
        add("health", std::nullopt, std::nullopt, std::max(years("bad_health_age"), now_), &Bets::get_sick);
        add("parent", std::nullopt, std::nullopt, std::max(years("bad_parent_age"), now_), &Bets::help_a_parent);
        add("old_care", std::nullopt, std::nullopt, std::max(years("bad_care_age"), now_), &Bets::need_care);
        add("growth", std::nullopt, std::nullopt, now_, &Bets::grow_less);
        add("flat", std::nullopt, std::nullopt, now_, &Bets::stay_flat);
        find_crash();
        add("inflation", std::nullopt, std::nullopt, now_, &Bets::prices_rise);
        add("creep", std::nullopt, std::nullopt, now_, &Bets::creep_more);
        const auto home = first_ahead(owns_home);
        if (home) {
            add("home_cost", home, std::nullopt, begins(*home), &Bets::home_costs_more);
        }
        if (const auto benefit = first_ahead(is_social_security)) {
            add("benefits", benefit, std::nullopt, begins(*benefit), &Bets::no_benefits);
        }
        find_good_bets();
    }

    void find_good_bets() {
        const std::size_t bad = bets_.size();
        if (best_) {
            add("job_more", best_, std::nullopt, begins(*best_), &Bets::job_pays_more);
        }
        if (best_ && begins(*best_) > now_) {
            add("job_early", best_, std::nullopt, std::max(begins(*best_) - years("good_job_early"), now_), &Bets::comes_early);
        }
        add("side", std::nullopt, std::nullopt, now_, &Bets::earn_on_the_side);
        if (const auto partner = earning_partner()) {
            add("partner_more", partner, std::nullopt, begins(*partner), &Bets::partner_earns_more);
        }
        if (const auto kids = first_ahead([](const Decision& decision) { return effect(decision, "kids_college") > 0; })) {
            add("college_less", kids, std::nullopt, begins(*kids), &Bets::college_costs_less);
        }
        add("windfall", std::nullopt, std::nullopt, std::max(years("good_windfall_age"), now_), &Bets::get_windfall);
        add("growth_more", std::nullopt, std::nullopt, now_, &Bets::grow_more);
        add("inflation_less", std::nullopt, std::nullopt, now_, &Bets::prices_rise_less);
        if (years("creep") != 0 || find_value(life_.base, "good_creep")->is_typed) {
            add("creep_less", std::nullopt, std::nullopt, now_, &Bets::creep_less);
        }
        if (const auto home = first_ahead(owns_home)) {
            add("home_help", home, std::nullopt, begins(*home), &Bets::family_helps);
        }
        for (std::size_t i = bad; i < bets_.size(); ++i) {
            bets_[i].setback.is_good = true;
            bets_[i].setback.is_ticked = is_chosen(("right_" + bets_[i].setback.bet).c_str());
        }
    }

    std::optional<std::size_t> earning_partner() const {
        for (std::size_t i = 0; i < life_.decisions.size(); ++i) {
            if (life_.decisions[i].is_on && effect(life_.decisions[i], "partner_comp") > 0) {
                return i;
            }
        }
        return std::nullopt;
    }

    void find_kids_cost() {
        for (std::size_t i = 0; i < life_.decisions.size(); ++i) {
            const Decision& kids = life_.decisions[i];
            const Money cost = kids.is_on && kids.kind == kinds::have_kids ? cost_of_kids(kids, begins(i)) : Money{};
            if (cost > Money{}) {
                add("kids_cost", i, std::nullopt, std::max(begins(i), now_), &Bets::kids_cost_more);
                bets_.back().setback.amount = cost;
                return;
            }
        }
    }

    static std::int64_t added_by_kids(const LifeValue& change) {
        const bool is_living_cost = change.item.starts_with(set_expense_prefix) && change.item != set_rent;
        return is_living_cost ? std::max<std::int64_t>(change.value - change.before.value_or(change.value), 0) : 0;
    }

    Money cost_of_kids(const Decision& kids, int born) const {
        double cost = 0.0;
        double living = 0.0;
        for (const LifeValue& change : kids.effects) {
            living += static_cast<double>(added_by_kids(change));
        }
        for (int since = 0; born + since < std::min(kids.until_age.value_or(oldest_age), years("end_age") + 1); ++since) {
            cost += living;
            for (const KidCost& part : kid_costs) {
                cost += kids_cost(kids, part, since);
            }
        }
        return Money{std::llround(cost)};
    }

    void find_crash() {
        for (std::size_t i = 0; i < life_.decisions.size(); ++i) {
            const Decision& stop = life_.decisions[i];
            if (stop.is_on && !stop.is_waiting && stops_work(stop) && (!retires_ || begins(i) > begins(*retires_))) {
                retires_ = i;
            }
        }
        if (retires_) {
            add("crash", retires_, std::nullopt, begins(*retires_), &Bets::market_falls);
        }
    }

    void find_job_loss() {
        const auto job = first_ahead(is_paid_job);
        if (life_.pay.check.total > Money{} && now_ + 1 < stops_ && (!job || now_ + 1 < begins(*job))) {
            add("job_lost", std::nullopt, job, std::max(years("bad_lost_age"), now_), &Bets::lose_job);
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

    void comes_late(Life& plan) const {
        const int age = begins(*best_) + years("bad_job_late");
        if (age >= best_job_ends_by()) {
            plan.decisions[*best_].is_on = false;
        }
        start_at(plan.decisions[*best_], age);
    }

    void ends_early(Life& plan) const {
        const Decision& job = plan.decisions[*best_];
        const int age = begins(plan, *best_) + years("bad_job_years");
        if (!job.is_on || age >= best_job_ends_by()) {
            return;
        }
        if (next_) {
            start_at(plan.decisions[*next_], age);
        } else {
            plan.decisions.push_back(new_job("A new job", age, life_.pay.check.total));
        }
    }

    void lose_job(Life& plan) const {
        const int age = std::max(years("bad_lost_age"), now_);
        bool has_moved_on = age >= stops_;
        for (std::size_t i = 0; i < life_.decisions.size(); ++i) {
            has_moved_on = has_moved_on || (plan.decisions[i].is_on && is_paid_job(life_.decisions[i]) && begins(plan, i) <= age);
        }
        if (!has_moved_on) {
            plan.decisions.push_back(new_job("You lose your job", age, Money{std::llround(amount_of(base_, "bad_lost_pay"))}));
        }
    }

    void is_replaced(Life& plan) const {
        const int age = std::max(years("bad_ai_age"), now_);
        if (age >= stops_) {
            return;
        }
        for (std::size_t i = 0; i < plan.decisions.size(); ++i) {
            const bool is_paid = i >= life_.decisions.size() || is_paid_job(life_.decisions[i]);
            if (is_paid && begins(plan, i) >= age) {
                plan.decisions[i].is_on = false;
            }
        }
        plan.decisions.push_back(new_job(replaced_job, age, Money{std::llround(amount_of(base_, "bad_ai_pay"))}));
    }

    void never_marry(Life& plan) const {
        for (std::size_t i = 0; i < life_.decisions.size(); ++i) {
            if (has_partner(life_.decisions[i]) && begins(i) > now_) {
                plan.decisions[i].is_on = false;
            }
        }
    }

    void partner_earns_less(Life& plan) const { scale_partner(plan, rate_of(base_, "bad_partner")); }

    void partner_earns_more(Life& plan) const { scale_partner(plan, 1.0 + rate_of(base_, "good_partner")); }

    void scale_partner(Life& plan, double times) const {
        for (std::size_t i = 0; i < life_.decisions.size(); ++i) {
            for (const char* item : {"partner_comp", "partner_pay", "partner_savings"}) {
                const std::int64_t pay = effect(life_.decisions[i], item);
                if (pay > 0) {
                    put_typed(plan.decisions[i].effects, item, std::llround(static_cast<double>(pay) * times));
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

    void kids_cost_more(Life& plan) const {
        const double times = 1.0 + rate_of(base_, "bad_kids_cost");
        for (std::size_t i = 0; i < life_.decisions.size(); ++i) {
            for (const KidCost& cost : kid_costs) {
                const std::string item{cost.item};
                const std::int64_t yearly = effect(life_.decisions[i], item);
                if (yearly > 0) {
                    put_typed(plan.decisions[i].effects, item, std::llround(static_cast<double>(yearly) * times));
                }
            }
            if (life_.decisions[i].kind != kinds::have_kids) {
                continue;
            }
            for (const LifeValue& change : life_.decisions[i].effects) {
                const std::int64_t added = added_by_kids(change);
                if (added > 0) {
                    put_typed(plan.decisions[i].effects, change.item, change.value + std::llround(static_cast<double>(added) * (times - 1.0)));
                }
            }
        }
    }

    static Decision event(const std::string& name, int age, const std::string& item, std::int64_t value) {
        Decision happens{.name = name, .kind = name, .is_on = true, .from_age = age, .is_from_age_typed = true};
        put_typed(happens.effects, item, value);
        return happens;
    }

    std::int64_t dollars(const char* item) const { return std::llround(amount_of(base_, item)); }

    std::int64_t planned(const Life& plan, std::size_t index, const char* item) const {
        const LifeValue* changed = find_value(plan.decisions[index].effects, item);
        return changed != nullptr && changed->is_typed ? changed->value : effect(life_.decisions[index], item);
    }

    void get_sick(Life& plan) const {
        plan.decisions.push_back(event("A health problem", std::max(years("bad_health_age"), now_), "one_off", -dollars("bad_health_cost")));
    }

    void help_a_parent(Life& plan) const {
        plan.decisions.push_back(event("A parent needs care", std::max(years("bad_parent_age"), now_), "one_off", -dollars("bad_parent_cost")));
    }

    void need_care(Life& plan) const {
        if (years("bad_care_years") > 0) {
            Decision care = event("You need care", std::max(years("bad_care_age"), now_), care_cost, dollars("bad_care_cost"));
            care.for_years = years("bad_care_years");
            plan.decisions.push_back(std::move(care));
        }
    }

    void stay_flat(Life& plan) const {
        if (years("bad_flat_years") > 0) {
            Decision flat = event("Investments stay flat", now_, "set:growth", 0);
            flat.for_years = years("bad_flat_years");
            plan.decisions.push_back(std::move(flat));
        }
    }

    void earn_on_the_side(Life& plan) const {
        if (years("good_side_until") > now_) {
            Decision side = event("A side business", now_, "add:pay", dollars("good_side_pay"));
            side.until_age = years("good_side_until");
            plan.decisions.push_back(std::move(side));
        }
    }

    void divorce(Life& plan) const {
        const int age = std::max(years("bad_divorce_age"), now_);
        bool is_married = false;
        for (std::size_t i = 0; i < life_.decisions.size(); ++i) {
            Decision& marriage = plan.decisions[i];
            if (marriage.is_on && has_partner(life_.decisions[i]) && begins(plan, i) < age) {
                marriage.for_years.reset();
                marriage.until_decision.clear();
                marriage.until_age = age;
                is_married = true;
            }
        }
        if (is_married) {
            plan.decisions.push_back(event("You divorce", age, "market_drop", dollars("bad_divorce_share")));
        }
    }

    void partner_stops(Life& plan) const {
        for (std::size_t i = 0; i < life_.decisions.size(); ++i) {
            const std::int64_t until = effect(life_.decisions[i], "partner_until", oldest_age);
            if (has_partner(life_.decisions[i]) || has_item(life_.decisions[i], "partner_pay")) {
                put_typed(plan.decisions[i].effects, "partner_until", std::min<std::int64_t>(until, years("bad_partner_stops")));
            }
        }
    }

    void partner_works_longer(Life& plan, int) const {
        for (std::size_t i = 0; i < life_.decisions.size(); ++i) {
            const std::int64_t until = effect(life_.decisions[i], "partner_until");
            if (until > 0 && planned(plan, i, "partner_until") >= until) {
                put_typed(plan.decisions[i].effects, "partner_until", std::max<std::int64_t>(until, years("plan_b_partner_until")));
            }
        }
    }

    bool buys_later_than(std::size_t index, int age) const {
        const Decision& home = life_.decisions[index];
        return home.is_on && !home.is_waiting && owns_home(home) && begins(index) >= std::max(age, now_ + 1);
    }

    void buy_earlier(Life& plan, int age) const {
        for (std::size_t i = 0; i < life_.decisions.size(); ++i) {
            if (buys_later_than(i, age)) {
                start_at(plan.decisions[i], std::max(begins(i) - years("plan_b_home_early"), now_));
            }
        }
    }

    void buy_later(Life& plan, int age) const {
        for (std::size_t i = 0; i < life_.decisions.size(); ++i) {
            if (buys_later_than(i, age)) {
                start_at(plan.decisions[i], std::min(begins(i) + years("plan_b_home_wait"), oldest_age));
            }
        }
    }

    void buy_cheaper(Life& plan, int age) const {
        for (std::size_t i = 0; i < life_.decisions.size(); ++i) {
            if (buys_later_than(i, age)) {
                reprice(plan, i, dollars("plan_b_home_price"));
            }
        }
    }

    void reprice(Life& plan, std::size_t home, std::int64_t price) const {
        std::vector<LifeValue>& effects = plan.decisions[home].effects;
        const auto before = static_cast<double>(effect(life_.decisions[home], "asset_price"));
        const LifeValue* fees = find_value(effects, set_rent);
        if (fees != nullptr && fees->is_typed && before > 0.0) {
            put_typed(effects, std::string{set_rent}, std::llround(static_cast<double>(fees->value) * static_cast<double>(price) / before));
        }
        put_typed(effects, "asset_price", price);
    }

    void home_costs_more(Life& plan) const {
        for (std::size_t i = 0; i < life_.decisions.size(); ++i) {
            if (buys_later_than(i, now_)) {
                const auto price = static_cast<double>(effect(life_.decisions[i], "asset_price"));
                reprice(plan, i, std::llround(price * (1.0 + rate_of(base_, "bad_home_cost"))));
            }
        }
    }

    void family_helps(Life& plan) const {
        for (std::size_t i = 0; i < life_.decisions.size(); ++i) {
            if (buys_later_than(i, now_)) {
                put_typed(plan.decisions[i].effects, "asset_help", effect(life_.decisions[i], "asset_help") + dollars("good_home_help"));
                return;
            }
        }
    }

    void college_costs_less(Life& plan) const {
        for (std::size_t i = 0; i < life_.decisions.size(); ++i) {
            const auto college = static_cast<double>(planned(plan, i, "kids_college"));
            if (college > 0.0) {
                put_typed(plan.decisions[i].effects, "kids_college", std::llround(college * (1.0 - rate_of(base_, "good_college"))));
            }
        }
    }

    void comes_early(Life& plan) const { start_at(plan.decisions[*best_], std::max(begins(*best_) - years("good_job_early"), now_)); }

    void creep_more(Life& plan) const { put_typed(plan.base, "creep", dollars("bad_creep")); }

    void creep_less(Life& plan) const { put_typed(plan.base, "creep", dollars("good_creep")); }

    void job_pays_less(Life& plan) const { scale_job(plan, 1.0 - rate_of(base_, "bad_job_pay")); }

    void job_pays_more(Life& plan) const { scale_job(plan, 1.0 + rate_of(base_, "good_job_pay")); }

    void scale_job(Life& plan, double times) const {
        std::vector<LifeValue>& effects = plan.decisions[*best_].effects;
        for (LifeValue& value : effects) {
            value.is_typed = value.is_typed && value.item != "set:pay";
        }
        const auto pay = static_cast<double>(total(life_.decisions[*best_]).cents);
        put_typed(effects, "comp", std::llround(pay * times));
    }

    void get_windfall(Life& plan) const {
        plan.decisions.push_back(event("A windfall", std::max(years("good_windfall_age"), now_), "one_off", dollars("good_windfall")));
    }

    void grow_more(Life& plan) const { put_typed(plan.base, "growth", std::llround(amount_of(base_, "good_growth"))); }

    void prices_rise_less(Life& plan) const { put_typed(plan.base, "raise", std::llround(amount_of(base_, "good_inflation"))); }

    void market_falls(Life& plan) const {
        put_typed(plan.decisions[*retires_].effects, "market_drop", std::llround(amount_of(base_, "crash")));
    }

    void prices_rise(Life& plan) const { put_typed(plan.base, "raise", std::llround(amount_of(base_, "bad_inflation"))); }

    void no_benefits(Life& plan) const {
        for (std::size_t i = 0; i < life_.decisions.size(); ++i) {
            plan.decisions[i].is_on = plan.decisions[i].is_on && !is_social_security(life_.decisions[i]);
        }
    }

    void spend_less(Life& plan, int age) const {
        plan.decisions.push_back(spending_change(age, std::llround(whole_percent - amount_of(base_, "plan_b_spending"))));
    }

    void spend_more(Life& plan, int age) const {
        plan.decisions.push_back(spending_change(age, std::llround(whole_percent + amount_of(base_, "plan_b_spending_more"))));
    }

    void leave_less(Life& plan, int) const {
        for (Decision& decision : plan.decisions) {
            if (has_item(decision, "leave")) {
                put_typed(decision.effects, "leave", std::llround(amount_of(base_, "plan_b_leave")));
            }
        }
    }

    void skip_home(Life& plan, int age) const {
        std::optional<int> moves_in;
        for (std::size_t i = 0; i < life_.decisions.size(); ++i) {
            const Decision& home = life_.decisions[i];
            if (home.is_on && !home.is_waiting && owns_home(home) && begins(i) >= age) {
                plan.decisions[i].is_on = false;
                moves_in = std::min(moves_in.value_or(oldest_age), begins(i));
            }
        }
        const LifeValue* rent = find_value(life_.base, "plan_b_rent");
        if (moves_in && rent != nullptr && rent->is_typed) {
            rent_for(plan, *moves_in, rent->value);
        }
    }

    void rent_for(Life& plan, int age, std::int64_t yearly) const {
        const std::string item{set_rent};
        for (std::size_t i = 0; i < life_.decisions.size(); ++i) {
            if (begins(i) >= age && has_item(life_.decisions[i], item)) {
                put_typed(plan.decisions[i].effects, item, yearly);
            }
        }
        Decision rental{.name = "Rent instead of buying", .kind = "Plan B", .is_on = true, .from_age = age, .is_from_age_typed = true};
        put_typed(rental.effects, item, yearly);
        plan.decisions.push_back(std::move(rental));
    }

    const Life& given_;
    const Life& life_;
    const Holdings& today_;
    Amounts base_;
    int now_;
    int stops_ = oldest_age + 1;
    std::optional<std::size_t> best_;
    std::optional<std::size_t> next_;
    std::optional<std::size_t> retires_;
    std::vector<Bet> bets_;
};

const std::array<Bets::Fix, 8> Bets::fixes{{{"plan_b_spend_less", &Bets::spend_less},
                                            {"plan_b_spend_more", &Bets::spend_more},
                                            {"plan_b_leave_less", &Bets::leave_less},
                                            {"plan_b_partner_works", &Bets::partner_works_longer},
                                            {"plan_b_early_home", &Bets::buy_earlier},
                                            {"plan_b_wait_home", &Bets::buy_later},
                                            {"plan_b_cheaper_home", &Bets::buy_cheaper},
                                            {"plan_b_skip_home", &Bets::skip_home}}};

}

Risks risks(const Life& given, const Life& life, const Holdings& today) {
    return Bets{given, life, today}.work_out();
}

}
