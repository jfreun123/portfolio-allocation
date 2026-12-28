/*
 * What really happened next to what the plan would have expected.
 *
 * It looks back over one stretch of the transaction history. saved is every
 * deposit less every withdrawal, and earned is what the investments made. What
 * the plan expects is this year's saving, for the part of a year that has gone
 * by, and its growth on what was there, with money added along the way counted
 * for half of the time. Money left in a bank account the app does not track is
 * not counted as saved.
 *
 * months is what being ahead or behind by now does to when work could stop, and
 * months_at_pace what saving at this rate from now on would do. Sooner is above
 * zero. The second is left out for less than shortest_pace, where one deposit
 * more or less would decide it.
 *
 * goal looks ahead the same way, to the end of this year, or of the next one from
 * months_for_next_year on. It goes through the plan a year at a time from today, so a
 * new job or a home in that stretch counts from when it starts. into_retirement is
 * the part of saved that goes to 401(k)s, and once is money in or out at one time.
 * These are the dollars the accounts would show, not today's money.
 */
#pragma once

#include "app/life/life.hpp"
#include "core/date.hpp"

#include <expected>
#include <filesystem>

namespace portfolio::app {

inline constexpr int shortest_pace = 330;
inline constexpr unsigned months_for_next_year = 10;

struct Tally {
    Money saved;
    Money earned;
};

struct Track {
    std::string period;
    Date from;
    Date to;
    Money opened;
    Tally actual;
    Tally planned;
    Money yearly;
    Money yearly_planned;
    std::optional<int> months;
    std::optional<int> months_at_pace;

    Money ahead() const { return actual.saved + actual.earned - planned.saved - planned.earned; }
};

struct Goal {
    Date from;
    Date to;
    Money opened;
    Tally planned;
    Money into_retirement;
    Money once;
};

struct TrackReport {
    std::vector<Track> tracks;
    std::optional<Goal> goal;
};

Date goal_date(Date today);
Goal goal(const std::vector<Flow>& flows, Money opened, Date today);
Tally planned_over(Money opened, Money yearly, double growth, double years);
std::expected<TrackReport, std::string> track(const std::filesystem::path& data_dir, const Holdings& today,
                                              std::optional<int> age_from_birth);

}
