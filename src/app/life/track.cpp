#include "app/life/track.hpp"

#include "app/gains.hpp"
#include "app/life/work_out.hpp"
#include "app/rebuild.hpp"
#include "app/transactions.hpp"
#include "app/life/actions.hpp"
#include "app/life/file.hpp"
#include "app/life/path.hpp"
#include "app/life/retire.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace portfolio::app {

namespace {

constexpr double days_in_a_year = 365.25;

int days_between(Date from, Date to) {
    return static_cast<int>((std::chrono::sys_days{to} - std::chrono::sys_days{from}).count());
}

Money scaled(Money amount, double times) {
    return Money{std::llround(static_cast<double>(amount.cents) * times)};
}

}

Tally planned_over(Money opened, Money yearly, double growth, double years) {
    const Money saved = scaled(yearly, years);
    const Money earned = scaled(opened, std::pow(1.0 + growth, years) - 1.0) + scaled(saved, std::pow(1.0 + growth, years / 2.0) - 1.0);
    return {saved, earned};
}

Date goal_date(Date today) {
    const bool is_next = static_cast<unsigned>(today.month()) >= months_for_next_year;
    return Date{today.year() + std::chrono::years{is_next ? 1 : 0}, std::chrono::December, std::chrono::day{31}};
}

Goal goal(const std::vector<Flow>& flows, Money opened, Date today) {
    Goal found{.from = today, .to = goal_date(today), .opened = opened};
    double left = days_between(found.from, found.to) / days_in_a_year;
    Money worth = opened;
    for (const Flow& flow : flows) {
        if (left <= 0.0) {
            break;
        }
        const double part = std::min(left, 1.0);
        const Money once{&flow == &flows.front() ? 0 : std::llround(flow.at_once)};
        const Tally tally = planned_over(worth + once, Money{std::llround(flow.invested)}, flow.growth, part);
        found.once += once;
        found.planned.saved += tally.saved;
        found.planned.earned += tally.earned;
        found.into_retirement += Money{std::llround(flow.saved * part)};
        worth += once + tally.saved + tally.earned;
        left -= part;
    }
    return found;
}

std::expected<TrackReport, std::string> track(const std::filesystem::path& data_dir, const Holdings& today,
                                              std::optional<int> age_from_birth) {
    if (!has_history(data_dir)) {
        return TrackReport{};
    }
    const auto history = gains(data_dir);
    if (!history) {
        return std::unexpected(history.error());
    }
    const auto table = read_life(data_dir);
    if (!table) {
        return std::unexpected(table.error());
    }
    const auto life = life_of(*table, today, age_from_birth);
    if (!life) {
        return std::unexpected(life.error());
    }
    if (life->steps.empty()) {
        return TrackReport{};
    }
    const LifeYear& this_year = life->steps.back().years.front();
    const double growth = find_value(life->base, "growth")->value / 10'000.0;
    std::vector<Track> found;
    for (std::size_t i = 0; i < history->periods.size(); ++i) {
        const GainPeriod& period = history->periods[i];
        const auto opened = portfolio_on(data_dir, period.from);
        if (!opened) {
            return std::unexpected(opened.error());
        }
        const int days = days_between(period.from, history->to);
        const double years = days / days_in_a_year;
        const Money earned = history->total.gain[i];
        Track row{.period = period.name, .from = period.from, .to = history->to, .opened = opened->value()};
        row.actual = {history->total.value - row.opened - earned, earned};
        row.yearly_planned = this_year.invested_today;
        row.planned = planned_over(row.opened, row.yearly_planned, growth, years);
        row.yearly = years > 0.0 ? scaled(row.actual.saved, 1.0 / years) : Money{};
        found.push_back(std::move(row));
    }
    const auto given = read_plan(*table);
    if (!given) {
        return std::unexpected(given.error());
    }
    Life plan = *given;
    plan.current_age = life->current_age;
    const std::optional<std::size_t> stop = last_stop(*life);
    const std::optional<int> stops = stop ? std::optional{start_age(life->decisions[*stop], *life->current_age)} : std::nullopt;
    for (Track& row : found) {
        const bool is_long_enough = days_between(row.from, row.to) >= shortest_pace;
        const Extra had_been_on_plan{.yearly = {}, .until = {}, .once = Money{} - row.ahead()};
        const Extra at_this_pace{.yearly = row.yearly - row.yearly_planned, .until = stops, .once = {}};
        const std::optional<int> missed = months_sooner(plan, had_been_on_plan, today);
        row.months = missed ? std::optional{-*missed} : std::nullopt;
        row.months_at_pace = is_long_enough ? months_sooner(plan, at_this_pace, today) : std::nullopt;
    }
    return TrackReport{std::move(found), goal(life->steps.back().flows, history->total.value, history->to)};
}

}
