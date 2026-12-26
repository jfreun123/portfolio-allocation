#include "app/benchmark.hpp"
#include "core/date.hpp"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>
#include <string>
#include <vector>

using namespace portfolio;

namespace {

struct Weeks {
    std::filesystem::path directory;
    std::vector<Date> dates;
    std::vector<double> growth;
};

Weeks alternating_weeks(int count, bool has_bills) {
    Weeks weeks{std::filesystem::temp_directory_path() / "portfolio-risk", {}, {}};
    std::filesystem::remove_all(weeks.directory);
    std::filesystem::create_directories(weeks.directory / "history");
    std::ofstream file{weeks.directory / "history" / "benchmarks.csv"};
    file << "symbol,name,date,price\n";
    std::chrono::sys_days day{Date{std::chrono::year{2026}, std::chrono::January, std::chrono::day{2}}};
    double market = 1000.0;
    double owner = 1.0;
    for (int week = 0; week <= count; ++week) {
        if (week > 0) {
            market *= week % 2 == 1 ? 1.02 : 0.99;
            owner *= week % 2 == 1 ? 1.04 : 0.98;
        }
        weeks.dates.push_back(Date{day});
        weeks.growth.push_back(owner);
        file << std::format("IDX,Index,{},{:.4f}\n", format_date(Date{day}), market);
        if (has_bills) {
            file << std::format("BIL,Treasury bills,{},50.0000\n", format_date(Date{day}));
        }
        day += std::chrono::days{7};
    }
    return weeks;
}

}

TEST_CASE("risk measures match figures worked out by hand") {
    const Weeks weeks = alternating_weeks(26, true);
    const auto report = app::risk(weeks.directory, weeks.dates, weeks.growth);
    REQUIRE(report);
    CHECK(report->weeks == 26);
    CHECK(report->risk_free_bp == 0);
    REQUIRE(report->rows.size() == 2);
    const app::RiskRow& owner = report->rows[0];
    const app::RiskRow& index = report->rows[1];
    CHECK(owner.volatility_bp == 2206);
    CHECK(owner.sharpe == 236);
    CHECK(owner.sortino == 510);
    CHECK(owner.worst_drop_bp == -200);
    CHECK(owner.beta == 200);
    CHECK(index.symbol == "IDX");
    CHECK(index.volatility_bp == 1103);
    CHECK(index.sharpe == 236);
    CHECK(index.worst_drop_bp == -100);
    CHECK(index.beta == 100);

    const auto listed = app::benchmarks(weeks.directory, weeks.dates, Money{100'000}, {}, 100'000.0);
    REQUIRE(listed);
    REQUIRE(listed->size() == 1);
    CHECK(listed->front().symbol == "IDX");
}

TEST_CASE("risk ignores dates between Fridays and is left out when it cannot be measured fairly") {
    Weeks weeks = alternating_weeks(26, true);
    weeks.dates.insert(weeks.dates.begin() + 1, Date{std::chrono::year{2026}, std::chrono::January, std::chrono::day{5}});
    weeks.growth.insert(weeks.growth.begin() + 1, 0.5);
    const auto with_monday = app::risk(weeks.directory, weeks.dates, weeks.growth);
    REQUIRE(with_monday);
    REQUIRE(with_monday->rows.size() == 2);
    CHECK(with_monday->rows[0].worst_drop_bp == -200);

    weeks.dates.erase(weeks.dates.begin() + 5);
    weeks.growth.erase(weeks.growth.begin() + 5);
    CHECK(app::risk(weeks.directory, weeks.dates, weeks.growth)->rows.empty());

    const Weeks brief = alternating_weeks(24, true);
    CHECK(app::risk(brief.directory, brief.dates, brief.growth)->rows.empty());
    const Weeks no_bills = alternating_weeks(26, false);
    CHECK(app::risk(no_bills.directory, no_bills.dates, no_bills.growth)->rows.empty());
}
