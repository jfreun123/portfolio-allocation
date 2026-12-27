#include "capi/life_json.hpp"

#include "capi/json.hpp"

#include <array>
#include <cmath>
#include <span>

namespace portfolio::capi {

namespace {

void write_age(Json& json, std::string_view name, const std::optional<int>& age) {
    json.key(name);
    if (age) {
        json.number(*age);
    } else {
        json.null();
    }
}

template <typename Items, typename Write>
void write_list(Json& json, std::string_view name, const Items& items, const Write& write) {
    json.key(name);
    json.begin_array();
    for (const auto& item : items) {
        write(json, item);
    }
    json.end_array();
}

void write_value(Json& json, const app::LifeValue& value) {
    json.begin_object();
    json.member("item", value.item);
    json.member_number("value", value.value);
    json.member_number("fallback", value.fallback);
    json.member_boolean("is_typed", value.is_typed);
    if (value.before) {
        json.member_number("before", *value.before);
    }
    json.end_object();
}

void write_pay(Json& json, const app::Pay& pay) {
    json.begin_object();
    json.member_boolean("is_given", pay.is_given);
    json.member_number("total", pay.check.total.cents);
    json.member_number("federal", pay.check.federal.cents);
    json.member_number("state", pay.check.state.cents);
    json.member_number("city", pay.check.city.cents);
    json.member_number("payroll", pay.check.payroll.cents);
    json.member_number("own", pay.check.own_401k.cents);
    json.member_number("match", pay.check.match.cents);
    json.member_number("take_home", pay.check.take_home.cents);
    json.end_object();
}

void write_partner(Json& json, const app::Partner& partner) {
    json.begin_object();
    json.member_number("take_home", partner.take_home.cents);
    json.member_number("saved", partner.saved.cents);
    json.member_number("tax_saved", partner.tax_saved.cents);
    json.end_object();
}

void write_shortfall(Json& json, const app::Shortfall& shortfall) {
    json.begin_object();
    json.member_number("first_age", shortfall.first_age);
    json.member_number("last_age", shortfall.last_age);
    json.member_number("worst", shortfall.worst.cents);
    json.end_object();
}

void write_line(Json& json, const app::BudgetLine& line) {
    json.begin_object();
    json.member("item", line.item);
    json.member_number("amount", line.amount.cents);
    json.member("source", line.source);
    json.end_object();
}

void write_stage(Json& json, const app::Stage& stage) {
    json.begin_object();
    json.member_number("first_age", stage.first_age);
    json.member_number("last_age", stage.last_age);
    json.member_number("own_pay", stage.own_pay.cents);
    json.member_number("partner_pay", stage.partner_pay.cents);
    json.member_number("contributed", stage.contributed.cents);
    write_list(json, "budget", stage.budget, write_line);
    write_list(json, "income", stage.income, write_line);
    json.end_object();
}

void write_outcome(Json& json, const app::Outcome& outcome) {
    json.begin_object();
    write_age(json, "runs_out", outcome.runs_out);
    write_age(json, "earliest", outcome.earliest);
    json.end_object();
}

void write_standing(Json& json, const app::Standing& standing) {
    json.member_boolean("is_moot", standing.is_moot);
    json.member("blocked_by", standing.blocked_by);
    json.member("opposite", standing.opposite);
}

void write_setback(Json& json, const app::Setback& setback) {
    json.begin_object();
    json.member("bet", setback.bet);
    json.member("decision", setback.decision);
    json.member("next", setback.next);
    json.member_number("age", setback.age);
    json.member_boolean("is_ticked", setback.is_ticked);
    json.member_boolean("is_good", setback.is_good);
    json.member_number("amount", setback.amount.cents);
    json.key("alone");
    write_outcome(json, setback.alone);
    write_standing(json, setback.standing);
    json.end_object();
}

void write_pay_from(Json& json, const app::PayFrom& pay) {
    json.begin_object();
    json.member_number("age", pay.age);
    json.member_number("total", pay.total.cents);
    json.end_object();
}

void write_story(Json& json, const app::Story& story) {
    json.begin_object();
    write_list(json, "pay", story.pay, write_pay_from);
    write_age(json, "married", story.married);
    json.member_number("partner_pay", story.partner_pay.cents);
    write_age(json, "partner_until", story.partner_until);
    write_age(json, "first_kid", story.first_kid);
    json.member_number("growth", story.growth);
    json.member_number("raise", story.raise);
    json.end_object();
}

void write_fix(Json& json, const app::Fix& fix) {
    json.begin_object();
    json.member("item", fix.item);
    json.key("alone");
    write_outcome(json, fix.alone);
    write_standing(json, fix.standing);
    json.end_object();
}

void write_action(Json& json, const app::Action& action) {
    json.begin_object();
    json.member("item", action.item);
    json.member("until", action.until);
    write_age(json, "months", action.months);
    json.member_number("saved", action.saved.cents);
    json.member_boolean("could_stop", action.could_stop);
    json.member_boolean("can_stop", action.can_stop);
    json.end_object();
}

void write_milestone(Json& json, const app::Milestone& milestone) {
    json.begin_object();
    json.member_number("age", milestone.age);
    json.member("text", milestone.text);
    json.end_object();
}

void write_decision(Json& json, const app::Decision& decision) {
    json.begin_object();
    json.member("name", decision.name);
    json.member("about", decision.about);
    json.member("kind", decision.kind);
    json.member("until_decision", decision.until_decision);
    json.member("warning", decision.warning);
    json.member_boolean("is_job", decision.is_job);
    json.member_boolean("is_on", decision.is_on);
    json.member_boolean("is_waiting", decision.is_waiting);
    write_age(json, "from_age", decision.from_age);
    write_age(json, "from_age_fallback", decision.from_age_fallback);
    json.member_boolean("is_from_age_typed", decision.is_from_age_typed);
    write_age(json, "until_age", decision.until_age);
    write_age(json, "for_years", decision.for_years);
    if (decision.partner) {
        json.key("partner");
        write_partner(json, *decision.partner);
    }
    write_age(json, "earliest", decision.earliest);
    write_age(json, "earliest_leaving_nothing", decision.earliest_leaving_nothing);
    write_list(json, "milestones", decision.milestones, write_milestone);
    write_list(json, "effects", decision.effects, write_value);
    json.key("pay");
    if (decision.pay) {
        write_pay(json, *decision.pay);
    } else {
        json.null();
    }
    json.end_object();
}

std::array<std::int64_t, 14> year_figures(const app::LifeYear& year) {
    return {year.age,
            year.invested.cents,
            year.net_worth.cents,
            year.assets.cents,
            year.invested_today.cents,
            year.net_worth_today.cents,
            year.assets_today.cents,
            year.contributed.cents,
            year.contributed_today.cents,
            year.pay_today.cents,
            year.housing_today.cents,
            year.costs_today.cents,
            std::llround(year.prices * 1'000'000.0),
            year.partner_today.cents};
}

void write_year(Json& json, const app::LifeYear& year) {
    json.begin_array();
    for (const std::int64_t figure : year_figures(year)) {
        json.number(figure);
    }
    json.end_array();
}

void write_step(Json& json, const app::LifeStep& step, std::span<const app::LifeYear> years) {
    json.begin_object();
    json.member("decision", step.decision);
    write_age(json, "runs_out", step.runs_out);
    write_list(json, "years", years, write_year);
    json.end_object();
}

void write_whole_step(Json& json, const app::LifeStep& step) {
    write_step(json, step, step.years);
}

void write_ending(Json& json, const app::LifeStep& step) {
    const std::span<const app::LifeYear> years{step.years};
    write_step(json, step, years.empty() ? years : years.last(1));
}

void write_life(Json& json, const app::Life& life, const app::Today& today) {
    json.begin_object();
    json.member_boolean("ok", true);
    json.member_number("today", today.holdings.net_worth.cents);
    json.member_number("retirement_today", today.holdings.retirement.cents);
    json.member_number("stocks_percent", std::llround(today.holdings.stocks * 100.0));
    json.member_number("mix_growth", life.mix_growth);
    json.key("pay");
    write_pay(json, life.pay);
    json.member_number("mix_crash", life.mix_crash);
    json.member_number("lasts_to", life.lasts_to);
    if (life.shortfall) {
        json.key("shortfall");
        write_shortfall(json, *life.shortfall);
    }
    write_age(json, "mistake", life.mistake);
    write_list(json, "stages", life.stages, write_stage);
    write_list(json, "setbacks", life.risks.setbacks, write_setback);
    write_list(json, "fixes", life.risks.fixes, write_fix);
    write_list(json, "actions", life.actions, write_action);
    json.key("together");
    write_outcome(json, life.risks.together);
    json.key("with_plan_b");
    write_outcome(json, life.risks.with_plan_b);
    write_age(json, "room", life.risks.room);
    json.key("story");
    write_story(json, life.risks.story);
    if (life.left_behind) {
        json.member_number("left_behind", life.left_behind->cents);
        json.member_number("left_in_home", life.left_in_home.cents);
    }
    json.member("birth_date", today.birth ? format_date(*today.birth) : "");
    write_age(json, "current_age", life.current_age);
    write_age(json, "age_from_birth", today.age);
    write_list(json, "templates", app::decision_templates(), [](Json& to, const std::string& name) { to.string(name); });
    write_list(json, "base", life.base, write_value);
    write_list(json, "decisions", life.decisions, write_decision);
    write_list(json, "steps", life.steps, write_whole_step);
    write_list(json, "without", life.without, write_ending);
    json.key("as_ticked");
    json.begin_array();
    if (life.risks.as_ticked != nullptr) {
        write_life(json, *life.risks.as_ticked, today);
    }
    json.end_array();
    json.end_object();
}

}

std::string life_json(const app::Life& life, const app::Today& today) {
    Json json;
    write_life(json, life, today);
    return json.text();
}

}
