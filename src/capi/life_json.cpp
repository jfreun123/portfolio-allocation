#include "capi/life_json.hpp"

#include "app/life/templates.hpp"
#include "capi/json.hpp"

#include <array>
#include <cmath>
#include <span>

namespace portfolio::capi {

namespace {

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
    write_optional(json, "runs_out", outcome.runs_out);
    write_optional(json, "earliest", outcome.earliest);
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
    write_optional(json, "married", story.married);
    json.member_number("partner_pay", story.partner_pay.cents);
    write_optional(json, "partner_until", story.partner_until);
    write_optional(json, "first_kid", story.first_kid);
    json.member_number("growth", story.growth);
    json.member_number("raise", story.raise);
    json.end_object();
}

void write_fix(Json& json, const app::Fix& fix) {
    json.begin_object();
    json.member("item", fix.item);
    json.key("without");
    write_outcome(json, fix.without);
    json.key("with");
    write_outcome(json, fix.with);
    write_standing(json, fix.standing);
    json.end_object();
}

void write_action(Json& json, const app::Action& action) {
    json.begin_object();
    json.member("item", action.item);
    json.member("until", action.until);
    write_optional(json, "months", action.months);
    json.member_number("saved", action.saved.cents);
    json.member_boolean("could_stop", action.could_stop);
    json.member_boolean("can_stop", action.can_stop);
    json.end_object();
}

void write_replay(Json& json, const app::Replay& replay) {
    json.begin_object();
    json.member_number("age", replay.age);
    write_optional(json, "safe_age", replay.safe_age);
    write_list(json, "starts", replay.starts, [](Json& to, const app::ReplayStart& start) {
        to.begin_object();
        to.member_number("year", start.year);
        write_optional(to, "runs_out", start.runs_out);
        to.end_object();
    });
    json.end_object();
}

void write_replay_year(Json& json, const app::ReplayYear& year) {
    const auto rate = [&](std::string_view name, double value) { json.member_number(name, std::llround(value * 10'000)); };
    json.begin_object();
    json.member_number("age", year.age);
    json.member_number("year", year.year);
    if (year.market) {
        rate("stocks", year.market->stocks);
        rate("bonds", year.market->bonds);
        rate("inflation", year.market->inflation);
    }
    rate("growth", year.growth);
    json.member_number("opened", year.opened.cents);
    json.member_number("made", year.made.cents);
    json.member_number("moved", year.moved.cents);
    json.member_number("closed", year.closed.cents);
    json.member_number("planned", year.planned.cents);
    json.member_boolean("is_broke", year.is_broke);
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
    write_optional(json, "from_age", decision.from_age);
    write_optional(json, "from_age_fallback", decision.from_age_fallback);
    json.member_boolean("is_from_age_typed", decision.is_from_age_typed);
    write_optional(json, "until_age", decision.until_age);
    write_optional(json, "for_years", decision.for_years);
    if (decision.partner) {
        json.key("partner");
        write_partner(json, *decision.partner);
    }
    write_optional(json, "earliest", decision.earliest);
    write_optional(json, "pension_from", decision.pension_from);
    write_optional(json, "earliest_leaving_nothing", decision.earliest_leaving_nothing);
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

std::array<std::int64_t, 15> year_figures(const app::LifeYear& year) {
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
            year.partner_today.cents,
            year.owed_today.cents};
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
    write_optional(json, "runs_out", step.runs_out);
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

void write_money(Json& json, std::string_view name, const std::optional<Money>& amount) {
    if (amount) {
        json.member_number(name, amount->cents);
    }
}

void write_plan(Json& json, const app::PlanSummary& plan) {
    json.begin_object();
    json.member("name", plan.name);
    json.member("problem", plan.problem);
    json.key("outcome");
    write_outcome(json, plan.outcome);
    write_optional(json, "safe_age", plan.safe_age);
    write_optional(json, "stops", plan.stops);
    write_money(json, "at_sixty", plan.at_sixty);
    write_money(json, "spent_after", plan.spent_after);
    json.member_number("at_end", plan.at_end.cents);
    json.member_number("home_at_end", plan.home_at_end.cents);
    json.member_number("last_age", plan.last_age);
    json.member_number("ticked", plan.ticked);
    write_list(json, "changes", plan.changes, [](Json& to, const app::PlanChange& change) {
        to.begin_object();
        to.member("decision", change.decision);
        to.member("item", change.item);
        to.member_number("now", change.now);
        to.member_number("there", change.there);
        to.end_object();
    });
    json.end_object();
}

void write_track(Json& json, const app::Track& track) {
    json.begin_object();
    json.member("period", track.period);
    json.member("from", format_date(track.from));
    json.member("to", format_date(track.to));
    json.member_number("opened", track.opened.cents);
    json.member_number("saved", track.actual.saved.cents);
    json.member_number("earned", track.actual.earned.cents);
    json.member_number("planned_saved", track.planned.saved.cents);
    json.member_number("planned_earned", track.planned.earned.cents);
    json.member_number("yearly", track.yearly.cents);
    json.member_number("yearly_planned", track.yearly_planned.cents);
    write_optional(json, "months", track.months);
    write_optional(json, "months_at_pace", track.months_at_pace);
    json.end_object();
}

void write_goal(Json& json, const app::Goal& goal) {
    json.begin_object();
    json.member("from", format_date(goal.from));
    json.member("to", format_date(goal.to));
    json.member_number("opened", goal.opened.cents);
    json.member_number("saved", goal.planned.saved.cents);
    json.member_number("earned", goal.planned.earned.cents);
    json.member_number("into_retirement", goal.into_retirement.cents);
    json.member_number("once", goal.once.cents);
    json.end_object();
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
    write_optional(json, "mistake", life.mistake);
    write_list(json, "stages", life.stages, write_stage);
    write_list(json, "setbacks", life.risks.setbacks, write_setback);
    write_list(json, "fixes", life.risks.fixes, write_fix);
    write_list(json, "actions", life.actions, write_action);
    if (life.replay) {
        json.key("replay");
        write_replay(json, *life.replay);
    }
    json.key("together");
    write_outcome(json, life.risks.together);
    json.key("with_plan_b");
    write_outcome(json, life.risks.with_plan_b);
    write_optional(json, "room", life.risks.room);
    json.key("story");
    write_story(json, life.risks.story);
    if (life.left_behind) {
        json.member_number("left_behind", life.left_behind->cents);
        json.member_number("left_in_home", life.left_in_home.cents);
    }
    json.member("birth_date", today.birth ? format_date(*today.birth) : "");
    write_optional(json, "current_age", life.current_age);
    write_optional(json, "age_from_birth", today.age);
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

std::string plans_json(const std::vector<app::PlanSummary>& plans) {
    Json json;
    json.begin_object();
    json.member_boolean("ok", true);
    write_list(json, "plans", plans, write_plan);
    json.end_object();
    return json.text();
}

std::string replay_json(const std::vector<app::ReplayYear>& years) {
    Json json;
    json.begin_object();
    json.member_boolean("ok", true);
    write_list(json, "years", years, write_replay_year);
    json.end_object();
    return json.text();
}

std::string track_json(const app::TrackReport& report) {
    Json json;
    json.begin_object();
    json.member_boolean("ok", true);
    write_list(json, "tracks", report.tracks, write_track);
    if (report.goal) {
        json.key("goal");
        write_goal(json, *report.goal);
    }
    json.end_object();
    return json.text();
}

std::string life_json(const app::Life& life, const app::Today& today) {
    Json json;
    write_life(json, life, today);
    return json.text();
}

}
