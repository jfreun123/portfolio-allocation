#include "app/life.hpp"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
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
    CHECK(folder.base("tax_drag", "20"));
    CHECK(folder.base("raise", "10"));
    CHECK(folder.base("pay", "$50,000"));
    CHECK(folder.base("retirement", "5,000"));
    CHECK(folder.base("expense:Rent", "24000"));
    CHECK(folder.base("expense:Food, out", "11000"));
    return folder;
}

}

TEST_CASE("if nothing changes, net worth grows after tax and adds what is left of pay") {
    const Folder folder = simple_life();
    const app::Life life = folder.read();
    REQUIRE(life.steps.size() == 1);
    const std::vector<app::LifeYear>& years = life.steps[0].years;
    REQUIRE(years.size() == 5);
    CHECK(years[0].net_worth == Money{10'000'000});
    CHECK(years[0].invested == Money{2'000'000});
    CHECK(years[1].net_worth == Money{12'800'000});
    CHECK(years[1].invested == Money{2'200'000});
    CHECK(years[1].invested_today == Money{2'000'000});
    CHECK(years[1].net_worth_today == Money{11'636'364});
    CHECK(years[2].net_worth == Money{16'024'000});
    CHECK_FALSE(life.steps[0].runs_out);
}

TEST_CASE("each decision forks the path before it, in order of age") {
    const Folder folder = simple_life();
    REQUIRE(app::add_decision(folder.path, "Something else", "Teach"));
    REQUIRE(app::add_decision(folder.path, "Something else", "Kids"));
    CHECK(folder.decision("Teach", "from_age", "42"));
    CHECK(folder.decision("Teach", "set:pay", "30000"));
    CHECK(folder.decision("Teach", "set:growth", "0"));
    CHECK(folder.decision("Kids", "from_age", "41"));
    CHECK(folder.decision("Kids", "until_age", "43"));
    CHECK(folder.decision("Kids", "add:expense:Rent", "1000"));
    CHECK(folder.decision("Kids", "add:expense:School", "3000"));

    app::Life life = folder.read();
    REQUIRE(life.steps.size() == 3);
    CHECK(life.steps[1].decision == "Kids");
    CHECK(life.steps[2].decision == "Teach");
    CHECK(life.decisions[0].name == "Teach");
    CHECK(life.steps[1].years[1].net_worth == life.steps[0].years[1].net_worth);
    CHECK(life.steps[1].years[1].invested_today == Money{1'600'000});
    CHECK(life.steps[1].years[3].invested_today == Money{2'000'000});
    CHECK(life.steps[2].years[2].net_worth == life.steps[1].years[2].net_worth);
    CHECK(life.steps[2].years[2].invested_today == Money{-400'000});
    CHECK(life.steps[2].years[3].invested_today == Money{0});
    CHECK(life.steps[2].years[4].net_worth == life.steps[2].years[3].net_worth);

    CHECK(folder.decision("Kids", "on", "0"));
    life = folder.read();
    REQUIRE(life.steps.size() == 2);
    CHECK(life.steps[1].decision == "Teach");
    CHECK(life.steps[1].years[2].invested_today == Money{0});
    CHECK(life.decisions.size() == 2);
}

TEST_CASE("one-off amounts and homes are paid at the age they happen, and running out is noticed") {
    const Folder folder = simple_life();
    REQUIRE(app::add_decision(folder.path, "Something else", "Condo"));
    CHECK(folder.decision("Condo", "from_age", "41"));
    CHECK(folder.decision("Condo", "asset_price", "100000"));
    CHECK(folder.decision("Condo", "asset_growth", "5"));
    CHECK(folder.decision("Condo", "one_off", "-10000"));
    app::LifeStep own = folder.read().steps[1];
    CHECK(own.years[0].assets == Money{});
    CHECK(own.years[1].assets == Money{10'500'000});
    CHECK(own.years[1].net_worth == Money{1'200'000});
    CHECK(own.years[2].assets == Money{11'025'000});
    CHECK_FALSE(own.runs_out);
    CHECK(folder.decision("Condo", "one_off", "-30000"));
    own = folder.read().steps[1];
    CHECK(own.runs_out == 41);
    CHECK(own.years[1].net_worth == Money{-1'000'000});
    CHECK(own.years[2].net_worth == Money{1'200'000});
}

TEST_CASE("decisions can be added, renamed and deleted, and bad input is refused") {
    const Folder folder = simple_life();
    const std::vector<app::LifeYear> before = folder.read().steps[0].years;
    for (const std::string& kind : app::decision_templates()) {
        CHECK(app::add_decision(folder.path, kind, kind));
    }
    CHECK_FALSE(app::add_decision(folder.path, "Have kids", "Have kids"));
    CHECK_FALSE(app::add_decision(folder.path, "Win the lottery", "Luck"));
    CHECK(folder.read().decisions.size() == app::decision_templates().size());
    REQUIRE(app::delete_decision(folder.path, "Retire / FI"));
    CHECK(folder.read().steps.back().years.back().net_worth == before.back().net_worth);
    REQUIRE(app::add_decision(folder.path, "Retire / FI", "Retire / FI"));
    CHECK(folder.decision("Retire / FI", "from_age", ""));
    CHECK(folder.decision("Social Security", "on", "0"));
    CHECK(folder.read().steps.back().years.back().invested_today == Money{-3'500'000});
    CHECK_FALSE(folder.decision("Missing", "from_age", "30"));
    CHECK_FALSE(folder.decision("Have kids", "set:luck", "1"));
    CHECK_FALSE(folder.decision("Have kids", "from_age", "30.5"));
    CHECK_FALSE(folder.base("growth", "1000"));
    CHECK_FALSE(folder.base("pay", "lots"));
    CHECK_FALSE(app::rename_decision(folder.path, "Have kids", "Move"));
    REQUIRE(app::rename_decision(folder.path, "Have kids", "Two kids"));
    CHECK(folder.read().decisions[1].name == "Two kids");
    REQUIRE(app::delete_decision(folder.path, "Two kids"));
    CHECK(folder.read().decisions.size() == app::decision_templates().size() - 1);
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
    CHECK(folder.read().steps.empty());
    CHECK(folder.base("current_age", "50"));
    CHECK(folder.read(26).steps[0].years.front().age == 50);
    CHECK(folder.base("current_age", ""));
    CHECK(folder.read(26).steps[0].years.front().age == 26);
}

TEST_CASE("a mortgage takes the down payment, then level payments that do not rise, for thirty years") {
    const Folder folder;
    CHECK(folder.base("current_age", "30"));
    CHECK(folder.base("end_age", "65"));
    CHECK(folder.base("growth", "0"));
    CHECK(folder.base("raise", "3"));
    CHECK(folder.base("start", "1000000"));
    REQUIRE(app::add_decision(folder.path, "Something else", "Home"));
    CHECK(folder.decision("Home", "from_age", "31"));
    CHECK(folder.decision("Home", "asset_price", "500000"));
    CHECK(folder.decision("Home", "asset_down", "20"));
    CHECK(folder.decision("Home", "asset_rate", "6"));
    const std::vector<app::LifeYear> years = folder.read().steps[1].years;
    CHECK(years[0].assets == Money{});
    CHECK(years[1].net_worth == Money{90'000'000});
    CHECK(years[1].assets == Money{10'000'000});
    CHECK(years[1].invested == Money{-2'877'843});
    CHECK(years[20].invested == Money{-2'877'843});
    CHECK(years[31].invested == Money{});
    CHECK(years[31].assets == Money{50'000'000});
    CHECK(years[2].assets > years[1].assets);
    CHECK(folder.decision("Home", "asset_rate", "0"));
    CHECK(folder.read().steps[1].years[2].assets == Money{11'333'333});
    CHECK(folder.decision("Home", "asset_down", "100"));
    CHECK(folder.read().steps[1].years[1].net_worth == Money{50'000'000});
    CHECK(folder.read().steps[1].years[1].invested == Money{});
}

TEST_CASE("the earliest age to retire is the first where money lasts, given the rest of the path") {
    const Folder folder;
    for (const auto& [item, value] : std::vector<std::pair<std::string, std::string>>{
             {"current_age", "30"}, {"end_age", "50"}, {"growth", "0"}, {"raise", "0"}, {"start", "0"}, {"pay", "30000"},
             {"expense:Living", "10000"}}) {
        CHECK(folder.base(item, value));
    }
    REQUIRE(app::add_decision(folder.path, "Retire / FI", "Retire"));
    CHECK(folder.decision("Retire", "from_age", "45"));
    CHECK(folder.read().decisions[0].earliest == 37);
    REQUIRE(app::add_decision(folder.path, "Social Security", "Benefits"));
    CHECK(folder.decision("Benefits", "from_age", "40"));
    CHECK(folder.decision("Benefits", "add:pay", "4000"));
    CHECK(folder.read().decisions[0].earliest == 36);
    CHECK_FALSE(folder.read().decisions[1].earliest);
    CHECK(folder.decision("Benefits", "on", "0"));
    REQUIRE(app::add_decision(folder.path, "Change jobs", "Teach"));
    CHECK(folder.decision("Teach", "from_age", "35"));
    CHECK(folder.decision("Teach", "set:pay", "15000"));
    CHECK(folder.read().decisions[0].earliest == 39);
    CHECK(folder.decision("Teach", "set:pay", "0"));
    CHECK_FALSE(folder.read().decisions[0].earliest);
    CHECK(folder.decision("Retire", "on", "0"));
    CHECK_FALSE(folder.read().decisions[0].earliest);
}
