/*
 * The plan again with markets that rise and fall as they really did.
 *
 * The plan grows by the same amount every year. This retires into each year
 * since 1928 instead and lives through what followed. Until work stops, and
 * after the record ends, savings grow as planned.
 *
 * Each year's return is stocks and ten-year Treasury bonds in the mix that would
 * earn what the plan expects in retirement, less that year's inflation. It is
 * then set against the average of all the years, so over the whole record it
 * comes to exactly what the plan expects. That leaves only the order good and
 * bad years came in. American markets did better than most plans count on, and
 * using them as they were would make every plan look safer than it is.
 *
 * safe_age is the first age that works in at least 90% of those years.
 *
 * replay_years is one of those starts a year at a time, in today's money. Each
 * year opens with what is saved, made is what markets did to it, and moved is the
 * rest: spending, taxes, Social Security and anything bought or sold. planned is
 * what the plan expects to be saved at the end of the same year. market is empty
 * once the record has ended, and is_broke is set from the year the money ran out.
 *
 * Returns are from Aswath Damodaran at NYU Stern, and inflation is the CPI.
 */
#pragma once

#include "app/life/walk.hpp"

namespace portfolio::app {

inline constexpr int first_market_year = 1928;
inline constexpr int safe_percent = 90;

struct MarketYear {
    double stocks = 0.0;
    double bonds = 0.0;
    double inflation = 0.0;
};

struct ReplayYear {
    int age = 0;
    int year = 0;
    std::optional<MarketYear> market;
    double growth = 0.0;
    Money opened;
    Money made;
    Money moved;
    Money closed;
    Money planned;
    bool is_broke = false;
};

std::vector<double> market_ups_and_downs(double planned_growth);
std::optional<Replay> replay(Life life, Holdings today);
std::vector<ReplayYear> replay_years(Life life, const Holdings& today, int first_year);

}
