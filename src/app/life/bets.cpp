#include "app/life/bets.hpp"

#include "app/life/changes.hpp"
#include "app/life/items.hpp"
#include "app/life/kids.hpp"
#include "app/life/outcome.hpp"
#include "app/life/social_security.hpp"
#include "app/life/standing.hpp"
#include "app/life/templates.hpp"
#include "app/life/timing.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <future>

namespace portfolio::app {

namespace {

struct Fix {
    const char* item;
    void (Changes::*apply)(Life&, int age) const;
};

constexpr std::array<Fix, 10> fixes{{{"plan_b_retire", &Changes::retire_at},
                                    {"plan_b_spend_less", &Changes::spend_less},
                                    {"plan_b_spend_more", &Changes::spend_more},
                                    {"plan_b_leave_less", &Changes::leave_less},
                                    {"plan_b_partner_works", &Changes::partner_works_longer},
                                    {"plan_b_early_home", &Changes::buy_earlier},
                                    {"plan_b_wait_home", &Changes::buy_later},
                                    {"plan_b_cheaper_home", &Changes::buy_cheaper},
                                    {"plan_b_cap_rent", &Changes::cap_rent},
                                    {"plan_b_skip_home", &Changes::skip_home}}};

struct Bet {
    Setback setback;
    void (Changes::*happen)(Life&) const;

    std::string item() const { return (setback.is_good ? "right_" : "wrong_") + setback.bet; }
};

class BetList {
public:
    explicit BetList(const Facts& facts) : facts_(facts), life_(facts.life) {
        find_work();
        find_family();
        find_health();
        find_money();
        is_good_ = true;
        find_good();
    }

    std::vector<Bet> found() && { return std::move(bets_); }

private:
    struct About {
        std::optional<std::size_t> decision;
        std::optional<std::size_t> next;
        int age = 0;
        Money amount;
    };

    void add(const char* bet, const About& about, void (Changes::*happen)(Life&) const) {
        const auto name = [&](std::optional<std::size_t> index) { return index ? life_.decisions[*index].name : std::string{}; };
        Bet found{.setback = {.bet = bet, .decision = name(about.decision), .next = name(about.next), .age = about.age, .is_good = is_good_, .amount = about.amount},
                  .happen = happen};
        found.setback.is_ticked = facts_.amount(found.item()) != 0;
        bets_.push_back(std::move(found));
    }

    int age_typed(const char* item) const { return std::max(facts_.years(item), facts_.now); }

    void find_work() {
        if (facts_.best) {
            const int begins = facts_.begins(*facts_.best);
            if (begins > facts_.now) {
                add("job_never", {.decision = facts_.best, .age = begins}, &Changes::never_comes);
                add("job_late", {.decision = facts_.best, .age = begins}, &Changes::comes_late);
            }
            add("job_short", {.decision = facts_.best, .next = facts_.next, .age = begins + facts_.years("bad_job_years")}, &Changes::ends_early);
            add("job_less", {.decision = facts_.best, .age = begins}, &Changes::job_pays_less);
        }
        const bool has_pay = life_.pay.check.total > Money{};
        const std::optional<std::size_t> job = facts_.first(is_paid_job);
        if (has_pay && facts_.now + 1 < std::min(facts_.stops, job ? facts_.begins(*job) : oldest_age)) {
            add("job_lost", {.next = job, .age = age_typed("bad_lost_age")}, &Changes::lose_job);
        }
        if (has_pay || facts_.best) {
            add("job_replaced", {.age = age_typed("bad_ai_age")}, &Changes::is_replaced);
        }
    }

    void find_family() {
        if (const auto wedding = facts_.first(has_partner)) {
            add("marry_never", {.decision = wedding, .age = facts_.begins(*wedding)}, &Changes::never_marry);
            add("divorce", {.decision = wedding, .age = age_typed("bad_divorce_age")}, &Changes::divorce);
        }
        if (const auto partner = earning_partner()) {
            add("partner", {.decision = partner, .age = facts_.begins(*partner)}, &Changes::partner_earns_less);
            if (facts_.years("bad_partner_stops") > 0) {
                add("partner_stops", {.decision = partner, .age = age_typed("bad_partner_stops")}, &Changes::partner_stops);
            }
        }
        if (const auto kids = facts_.first([](const Decision& decision) { return decision.kind == kinds::have_kids; })) {
            add("kids_early", {.decision = kids, .age = facts_.begins(*kids)}, &Changes::kids_come_early);
        }
        for (std::size_t i = 0; i < life_.decisions.size(); ++i) {
            const Decision& kids = life_.decisions[i];
            const Money cost = kids.is_on && kids.kind == kinds::have_kids ? cost_of_kids(kids, facts_.begins(i)) : Money{};
            if (cost > Money{}) {
                add("kids_cost", {.decision = i, .age = facts_.begins(i), .amount = cost}, &Changes::kids_cost_more);
                return;
            }
        }
    }

    void find_health() {
        add("health", {.age = age_typed("bad_health_age")}, &Changes::get_sick);
        add("parent", {.age = age_typed("bad_parent_age")}, &Changes::help_a_parent);
        add("old_care", {.age = age_typed("bad_care_age")}, &Changes::need_care);
    }

    void find_money() {
        add("growth", {.age = facts_.now}, &Changes::grow_less);
        add("flat", {.age = facts_.now}, &Changes::stay_flat);
        if (facts_.retires) {
            add("crash", {.decision = facts_.retires, .age = facts_.begins(*facts_.retires)}, &Changes::market_falls);
        }
        add("inflation", {.age = facts_.now}, &Changes::prices_rise);
        add("creep", {.age = facts_.now}, &Changes::creep_more);
        if (const auto home = facts_.first(owns_home)) {
            add("home_cost", {.decision = home, .age = facts_.begins(*home)}, &Changes::home_costs_more);
        }
        if (const auto benefit = facts_.first(is_social_security)) {
            add("benefits", {.decision = benefit, .age = facts_.begins(*benefit)}, &Changes::no_benefits);
        }
    }

    void find_good() {
        if (facts_.best) {
            const int begins = facts_.begins(*facts_.best);
            add("job_more", {.decision = facts_.best, .age = begins}, &Changes::job_pays_more);
            if (begins > facts_.now) {
                add("job_early", {.decision = facts_.best, .age = std::max(begins - facts_.years("good_job_early"), facts_.now)}, &Changes::comes_early);
            }
        }
        add("side", {.age = facts_.now}, &Changes::earn_on_the_side);
        if (const auto partner = earning_partner()) {
            add("partner_more", {.decision = partner, .age = facts_.begins(*partner)}, &Changes::partner_earns_more);
        }
        if (const auto kids = facts_.first([](const Decision& decision) { return effect(decision, "kids_college") > 0; })) {
            add("college_less", {.decision = kids, .age = facts_.begins(*kids)}, &Changes::college_costs_less);
        }
        add("windfall", {.age = age_typed("good_windfall_age")}, &Changes::get_windfall);
        add("growth_more", {.age = facts_.now}, &Changes::grow_more);
        add("inflation_less", {.age = facts_.now}, &Changes::prices_rise_less);
        if (facts_.amount("creep") != 0 || find_value(life_.base, "good_creep")->is_typed) {
            add("creep_less", {.age = facts_.now}, &Changes::creep_less);
        }
        if (const auto home = facts_.first(owns_home)) {
            add("home_help", {.decision = home, .age = facts_.begins(*home)}, &Changes::family_helps);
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

    Money cost_of_kids(const Decision& kids, int born) const {
        double living = 0.0;
        for (const LifeValue& change : kids.effects) {
            living += static_cast<double>(added_by_kids(change));
        }
        double cost = 0.0;
        for (int since = 0; born + since < std::min(kids.until_age.value_or(oldest_age), facts_.years("end_age") + 1); ++since) {
            cost += living;
            for (const KidCost& part : kid_costs) {
                cost += kids_cost(kids, part, since);
            }
        }
        return Money{std::llround(cost)};
    }

    const Facts& facts_;
    const Life& life_;
    bool is_good_ = false;
    std::vector<Bet> bets_;
};

struct Ticked {
    Life plan;
    int since = 0;
};

template <typename Work>
auto start(Work work, Life plan, const Holdings& today) {
    return std::async(std::launch::async, work, std::move(plan), today);
}

class Bets {
public:
    Bets(const Life& given, const Life& life, const Holdings& today) : given_(given), today_(today), facts_(life), changes_(facts_), bets_(BetList{facts_}.found()) {}

    Risks work_out() const {
        const Ticks ticks = chosen();
        const Ticked bets = with_bets(ticks);
        const Life everything = with_fixes(bets, ticks);

        std::vector<std::future<Outcome>> alone;
        for (const Bet& bet : bets_) {
            Life plan = given_;
            (changes_.*bet.happen)(plan);
            alone.push_back(start(outcome, std::move(plan), today_));
        }
        std::vector<std::future<Outcome>> switched;
        for (std::size_t i = 0; i < fixes.size(); ++i) {
            switched.push_back(start(outcome, with_fixes(bets, switching(ticks, i)), today_));
        }
        std::future<Outcome> together = start(outcome, bets.plan, today_);
        std::future<Outcome> with_plan_b = start(outcome, everything, today_);
        std::future<Story> story = start(tell, everything, today_);
        std::future<std::optional<int>> room;
        if (facts_.retires) {
            room = std::async(std::launch::async, room_to_spend, everything, bets.since, today_);
        }
        const std::vector<Standing> standings =
            find_standings(items(), ticks, [this](const Ticks& ticked) { return trace(with_fixes(with_bets(ticked), ticked), today_); });

        Risks risks;
        for (std::size_t i = 0; i < bets_.size(); ++i) {
            risks.setbacks.push_back(bets_[i].setback);
            risks.setbacks.back().alone = alone[i].get();
            risks.setbacks.back().standing = standings[i];
        }
        risks.together = together.get();
        risks.with_plan_b = with_plan_b.get();
        for (std::size_t i = 0; i < fixes.size(); ++i) {
            const bool is_ticked = ticks[bets_.size() + i];
            const Outcome other = switched[i].get();
            risks.fixes.push_back({.item = fixes[i].item,
                                   .without = is_ticked ? other : risks.with_plan_b,
                                   .with = is_ticked ? risks.with_plan_b : other,
                                   .standing = standings[bets_.size() + i]});
        }
        risks.room = room.valid() ? room.get() : std::nullopt;
        risks.story = story.get();
        const bool is_changed = std::find(ticks.begin(), ticks.end(), true) != ticks.end();
        risks.as_ticked = is_changed ? std::make_shared<Life>(everything) : nullptr;
        return risks;
    }

private:
    std::vector<std::string> items() const {
        std::vector<std::string> found;
        for (const Bet& bet : bets_) {
            found.push_back(bet.item());
        }
        for (const Fix& fix : fixes) {
            found.push_back(fix.item);
        }
        return found;
    }

    Ticks chosen() const {
        Ticks ticks;
        for (const std::string& item : items()) {
            ticks.push_back(facts_.amount(item) != 0);
        }
        return ticks;
    }

    static Ticks switching(Ticks ticks, std::size_t fix) {
        const std::size_t first = ticks.size() - fixes.size();
        const bool is_ticked = ticks[first + fix];
        ticks[first + fix] = !is_ticked;
        for (std::size_t i = 0; i < fixes.size(); ++i) {
            ticks[first + i] = ticks[first + i] && (is_ticked || opposite_of(fixes[fix].item) != fixes[i].item);
        }
        return ticks;
    }

    Ticked with_bets(const Ticks& ticks) const {
        Ticked ticked{given_};
        std::optional<int> since;
        for (std::size_t i = 0; i < bets_.size(); ++i) {
            if (ticks[i]) {
                (changes_.*bets_[i].happen)(ticked.plan);
                since = std::min(since.value_or(oldest_age), bets_[i].setback.age);
            }
        }
        ticked.since = since.value_or(facts_.now);
        return ticked;
    }

    Life with_fixes(Ticked ticked, const Ticks& ticks) const {
        for (std::size_t i = 0; i < fixes.size(); ++i) {
            if (ticks[bets_.size() + i]) {
                (changes_.*fixes[i].apply)(ticked.plan, ticked.since);
            }
        }
        return std::move(ticked.plan);
    }

    const Life& given_;
    const Holdings& today_;
    Facts facts_;
    Changes changes_;
    std::vector<Bet> bets_;
};

}

Risks risks(const Life& given, const Life& life, const Holdings& today) {
    return Bets{given, life, today}.work_out();
}

}
