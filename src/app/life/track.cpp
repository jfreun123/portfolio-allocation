#include "app/life/track.hpp"

#include "app/estimate.hpp"
#include "app/life/actions.hpp"
#include "app/life/file.hpp"
#include "app/life/path.hpp"
#include "app/life/retire.hpp"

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

std::expected<std::vector<Track>, std::string> track(const std::filesystem::path& data_dir, const Holdings& today,
                                                     std::optional<int> age_from_birth) {
    if (!has_history(data_dir)) {
        return std::vector<Track>{};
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
        return std::vector<Track>{};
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
    return found;
}

}
