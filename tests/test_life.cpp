#include "app/life.hpp"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cmath>
#include <filesystem>
#include <string>

using namespace portfolio;

namespace {

struct Folder {
    std::filesystem::path path = std::filesystem::temp_directory_path() / "portfolio-life";

    Folder() {
        std::filesystem::remove_all(path);
        std::filesystem::create_directories(path);
    }
    bool base(const std::string& item, const std::string& value) const {
        return app::set_life(path, "base", "", item, value).has_value();
    }
    bool decision(const std::string& name, const std::string& item, const std::string& value) const {
        return app::set_life(path, "decision", name, item, value).has_value();
    }
    bool path_has(const std::string& name, const std::string& decision, bool is_on = true) const {
        return app::set_life(path, "path", name, "decision:" + decision, is_on ? "1" : "").has_value();
    }
    app::Life read(std::optional<int> age = std::nullopt) const {
        const auto found = app::life(path, Money{10'000'000}, age);
        REQUIRE(found);
        return *found;
    }
};

Folder simple_life() {
    Folder folder;
    CHECK(folder.base("current_age", "40"));
    CHECK(folder.base("end_age", "44"));
    CHECK(folder.base("growth", "10%"));
    CHECK(folder.base("volatility", "0"));
    CHECK(folder.base("tax_drag", "20"));
    CHECK(folder.base("pay_growth", "10"));
    CHECK(folder.base("inflation", "10"));
    CHECK(folder.base("pay", "$50,000"));
    CHECK(folder.base("retirement", "5,000"));
    CHECK(folder.base("expense:Rent", "24000"));
    CHECK(folder.base("expense:Food, out", "11000"));
    return folder;
}

}

TEST_CASE("life as it is grows after tax and adds what is left of pay") {
    const Folder folder = simple_life();
    const app::Life life = folder.read();
    REQUIRE(life.paths.size() == 1);
    const std::vector<app::LifeYear>& years = life.paths[0].years;
    REQUIRE(years.size() == 5);
    CHECK(years[0].net_worth == Money{10'000'000});
    CHECK(years[0].invested == Money{2'000'000});
    CHECK(years[1].net_worth == Money{12'800'000});
    CHECK(years[1].invested == Money{2'200'000});
    CHECK(years[1].invested_today == Money{2'000'000});
    CHECK(years[1].net_worth_today == Money{11'636'364});
    CHECK(years[2].net_worth == Money{16'024'000});
    CHECK_FALSE(life.paths[0].runs_out);
}

TEST_CASE("decisions change what they name while they last, and stack") {
    const Folder folder = simple_life();
    REQUIRE(app::add_decision(folder.path, "Something else", "Teach"));
    REQUIRE(app::add_decision(folder.path, "Something else", "Kids"));
    CHECK(folder.decision("Teach", "from_age", "41"));
    CHECK(folder.decision("Teach", "set:pay", "30000"));
    CHECK(folder.decision("Teach", "set:expense:Rent", "20000"));
    CHECK(folder.decision("Teach", "set:growth", "0"));
    CHECK(folder.decision("Kids", "from_age", "41"));
    CHECK(folder.decision("Kids", "until_age", "42"));
    CHECK(folder.decision("Kids", "add:expense:Rent", "1000"));
    CHECK(folder.decision("Kids", "add:expense:School", "3000"));
    REQUIRE(app::set_life(folder.path, "path", "Both", "", ""));
    CHECK(folder.path_has("Both", "Kids"));
    CHECK(folder.path_has("Both", "Teach"));

    const app::Life life = folder.read();
    REQUIRE(life.paths.size() == 2);
    const std::vector<app::LifeYear>& years = life.paths[1].years;
    CHECK(years[0].invested == Money{2'000'000});
    CHECK(years[1].invested_today == Money{0});
    CHECK(years[2].net_worth == years[1].net_worth);
    CHECK(years[2].invested_today == Money{400'000});
    CHECK(life.paths[0].years[1].invested_today == Money{2'000'000});
}

TEST_CASE("one-off amounts and homes are paid at the age they happen, and running out is noticed") {
    const Folder folder = simple_life();
    REQUIRE(app::add_decision(folder.path, "Something else", "Condo"));
    CHECK(folder.decision("Condo", "from_age", "41"));
    CHECK(folder.decision("Condo", "asset_price", "100000"));
    CHECK(folder.decision("Condo", "asset_growth", "5"));
    CHECK(folder.decision("Condo", "one_off", "-10000"));
    REQUIRE(app::set_life(folder.path, "path", "Own", "", ""));
    CHECK(folder.path_has("Own", "Condo"));
    app::Life life = folder.read();
    CHECK(life.paths[1].years[0].assets == Money{});
    CHECK(life.paths[1].years[1].assets == Money{10'500'000});
    CHECK(life.paths[1].years[1].net_worth == Money{1'200'000});
    CHECK(life.paths[1].years[2].assets == Money{11'025'000});
    CHECK_FALSE(life.paths[1].runs_out);
    CHECK(folder.decision("Condo", "one_off", "-30000"));
    life = folder.read();
    CHECK(life.paths[1].runs_out == 41);
    CHECK(life.paths[1].years[1].net_worth == Money{-1'000'000});
    CHECK(life.paths[1].years[2].net_worth == Money{1'200'000});
    CHECK(folder.path_has("Own", "Condo", false));
    CHECK(folder.read().paths[1].years[1].net_worth == Money{12'800'000});
}

TEST_CASE("decisions and paths can be added, renamed and deleted, and bad input is refused") {
    const Folder folder = simple_life();
    for (const std::string& kind : app::decision_templates()) {
        CHECK(app::add_decision(folder.path, kind, kind));
    }
    CHECK_FALSE(app::add_decision(folder.path, "Kids", "Kids"));
    CHECK_FALSE(app::add_decision(folder.path, "Win the lottery", "Luck"));
    CHECK(folder.read().decisions.size() == app::decision_templates().size());
    REQUIRE(app::set_life(folder.path, "path", "A", "", ""));
    CHECK_FALSE(app::set_life(folder.path, "path", "A", "", ""));
    CHECK_FALSE(app::set_life(folder.path, "path", "As things are", "", ""));
    CHECK(folder.path_has("A", "Kids"));
    CHECK_FALSE(folder.path_has("A", "Missing"));
    CHECK_FALSE(folder.decision("Kids", "set:luck", "1"));
    CHECK_FALSE(folder.decision("Kids", "from_age", "30.5"));
    CHECK_FALSE(folder.base("growth", "1000"));
    CHECK_FALSE(folder.base("pay", "lots"));
    REQUIRE(app::rename_life(folder.path, "decision", "Kids", "Two kids"));
    CHECK(folder.read().paths[1].decisions == std::vector<std::string>{"Two kids"});
    REQUIRE(app::delete_life(folder.path, "decision", "Two kids"));
    CHECK(folder.read().paths[1].decisions.empty());
    REQUIRE(app::rename_life(folder.path, "path", "A", "B"));
    CHECK(folder.read().paths[1].name == "B");
    REQUIRE(app::delete_life(folder.path, "path", "B"));
    CHECK(folder.read().paths.size() == 1);
}

TEST_CASE("a date of birth gives the current age") {
    const Folder folder;
    const Date birth{std::chrono::year{2000}, std::chrono::June, std::chrono::day{15}};
    const auto on = [&](unsigned month, unsigned day) {
        return app::age_on(birth, Date{std::chrono::year{2026}, std::chrono::month{month}, std::chrono::day{day}});
    };
    CHECK(on(6, 14) == 25);
    CHECK(on(6, 15) == 26);
    CHECK(on(12, 1) == 26);
    CHECK_FALSE(app::birth_date(folder.path)->has_value());
    REQUIRE(app::set_birth_date(folder.path, birth));
    CHECK(**app::birth_date(folder.path) == birth);
    CHECK(folder.read().paths[0].years.empty());
    CHECK(folder.base("current_age", "50"));
    CHECK(folder.read(26).paths[0].years.front().age == 26);
}

TEST_CASE("without swings every market run is the steady one") {
    const Folder folder = simple_life();
    for (const app::LifeYear& year : folder.read().paths[0].years) {
        CHECK(year.low == year.net_worth);
        CHECK(year.high == year.net_worth);
        CHECK(year.middle_today == year.net_worth_today);
        CHECK(year.lasts == 10'000);
    }
}

TEST_CASE("market runs spread around the steady figure, repeat, and count running out") {
    const Folder folder;
    CHECK(folder.base("current_age", "60"));
    CHECK(folder.base("end_age", "90"));
    CHECK(folder.base("growth", "7"));
    CHECK(folder.base("volatility", "16"));
    CHECK(folder.base("inflation", "0"));
    const app::LifePath untouched = folder.read().paths[0];
    const app::LifeYear& last = untouched.years.back();
    CHECK(last.low < last.middle);
    CHECK(last.middle < last.high);
    CHECK(std::abs(static_cast<double>(last.middle.cents) / static_cast<double>(last.net_worth.cents) - 1.0) < 0.05);
    CHECK(last.lasts == 10'000);

    CHECK(folder.base("expense:Living", "6500"));
    const app::LifePath spending = folder.read().paths[0];
    CHECK_FALSE(spending.runs_out);
    CHECK(spending.years.back().lasts > 4'000);
    CHECK(spending.years.back().lasts < 9'000);
    CHECK(spending.lasts_if_slower < spending.years.back().lasts);
    CHECK(folder.read().paths[0].years.back().low == spending.years.back().low);
    int counted = 0;
    for (const app::EndingBin& bin : spending.endings) {
        counted += bin.share;
    }
    CHECK(counted == 10'000);
    CHECK(spending.endings.front().has_run_out);
    CHECK(spending.endings.front().share == 10'000 - spending.years.back().lasts);
    CHECK_FALSE(untouched.endings.front().has_run_out);
    REQUIRE(spending.samples.size() == 4);
    CHECK(spending.samples[0].name == "Worst");
    CHECK(spending.samples[0].runs_out);
    CHECK_FALSE(spending.samples[3].runs_out);
    for (std::size_t sample = 1; sample < 4; ++sample) {
        CHECK(spending.samples[0].years.back().net_worth < spending.samples[sample].years.back().net_worth);
    }
    CHECK(untouched.samples[1].years.back().net_worth >= last.middle);
    const std::vector<app::SampleYear>& best = untouched.samples[3].years;
    CHECK(best.size() == untouched.years.size());
    for (std::size_t year = 1; year < best.size(); ++year) {
        const double grown = static_cast<double>(best[year - 1].net_worth.cents) * (1.0 + best[year].growth / 10'000.0);
        CHECK(std::abs(grown / static_cast<double>(best[year].net_worth.cents) - 1.0) < 0.001);
    }
    for (std::size_t year = 1; year < spending.years.size(); ++year) {
        CHECK(spending.years[year].lasts <= spending.years[year - 1].lasts);
    }
}

TEST_CASE("a goal to leave behind outlives its decision, stacks, and counts a home") {
    const Folder folder = simple_life();
    const app::LifeYear end = folder.read().paths[0].years.back();
    CHECK(folder.read().paths[0].leaves == 10'000);
    REQUIRE(app::add_decision(folder.path, "Kids", "Kids"));
    CHECK(folder.decision("Kids", "from_age", "41"));
    CHECK(folder.decision("Kids", "until_age", "42"));
    CHECK(folder.decision("Kids", "add:leave", plain_money(end.net_worth_today - Money{5'000})));
    REQUIRE(app::set_life(folder.path, "path", "Family", "", ""));
    CHECK(folder.path_has("Family", "Kids"));
    app::Life life = folder.read();
    CHECK(life.paths[0].goal == Money{});
    CHECK(life.paths[1].goal_today == end.net_worth_today - Money{5'000});
    CHECK(life.paths[1].leaves == 10'000);
    CHECK(folder.base("leave", "100"));
    life = folder.read();
    CHECK(life.paths[1].goal_today == end.net_worth_today + Money{5'000});
    CHECK(life.paths[1].leaves == 0);
    CHECK(life.paths[1].years.back().lasts == 10'000);
    CHECK(folder.decision("Kids", "asset_price", "10000"));
    CHECK(folder.decision("Kids", "asset_growth", "50"));
    CHECK(folder.read().paths[1].leaves == 10'000);
}
