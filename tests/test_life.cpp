#include "app/life/edit.hpp"
#include "app/life/templates.hpp"
#include "app/life/work_out.hpp"
#include "app/life/life.hpp"
#include "app/life/kids.hpp"
#include "app/life/path.hpp"
#include "app/life/plans.hpp"
#include "app/life/replay.hpp"
#include "app/life/track.hpp"
#include "app/profile.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <string>
#include <tuple>

using namespace portfolio;

namespace {

struct Folder {
    std::filesystem::path path = std::filesystem::temp_directory_path() / "portfolio-life";
    Money retirement;
    double stocks = 1.0;
    Money contributed;

    Folder() {
        std::filesystem::remove_all(path);
        std::filesystem::create_directories(path);
        CHECK(base("creep", "0"));
        CHECK(base("withdraw_tax", "0"));
        CHECK(base("crash", "0"));
    }
    bool base(const std::string& item, const std::string& value) const {
        return app::set_life(path, "base", "", item, value).has_value();
    }
    bool decision(const std::string& name, const std::string& item, const std::string& value) const {
        return app::set_life(path, "decision", name, item, value).has_value();
    }
    app::Life read(std::optional<int> age = std::nullopt) const {
        const auto found = app::life(path, app::Holdings{Money{10'000'000}, retirement, stocks, contributed}, age);
        REQUIRE(found);
        return *found;
    }
};

void add_retirement(const Folder& folder, const std::string& name) {
    REQUIRE(app::add_decision(folder.path, "Retire / FI", name));
    CHECK(app::set_life(folder.path, "default", name, "set:expense:Rent / owning", ""));
    CHECK(app::set_life(folder.path, "default", name, "set:expense:Vacation", ""));
}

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
    CHECK(years[1].contributed == Money{550'000});
    CHECK(years[1].contributed_today == Money{500'000});
    CHECK(years[1].net_worth == Money{12'800'000});
    CHECK(years[1].invested == Money{2'200'000});
    CHECK(years[1].invested_today == Money{2'000'000});
    CHECK(years[1].net_worth_today == Money{11'636'364});
    CHECK(years[2].net_worth == Money{16'034'000});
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

TEST_CASE("a home keeps up with prices unless told otherwise") {
    const Folder folder = simple_life();
    CHECK(folder.base("raise", "4"));
    REQUIRE(app::add_decision(folder.path, "Buy a home", "Home"));
    CHECK(folder.decision("Home", "from_age", "41"));
    const app::LifeStep home = folder.read().steps.back();
    CHECK(app::set_life(folder.path, "default", "Home", "asset_down", ""));
    CHECK(app::set_life(folder.path, "default", "Home", "asset_rate", ""));
    const app::LifeStep paid = folder.read().steps.back();
    CHECK(std::abs(paid.years[1].assets_today.cents - paid.years.back().assets_today.cents) <= 1);
    CHECK(home.years[1].assets_today < paid.years[1].assets_today);
    CHECK(paid.years[1].owed_today == Money{});
    CHECK(home.years[1].owed_today > Money{});
    CHECK(std::abs((home.years[1].assets_today + home.years[1].owed_today - paid.years[1].assets_today).cents) <= 2);
    CHECK(home.years.back().owed_today < home.years[1].owed_today);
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
    CHECK(own.years[1].net_worth == Money{-1'050'000});
    CHECK(own.years[2].net_worth == Money{1'150'000});
}

TEST_CASE("decisions can be added, renamed and deleted, and bad input is refused") {
    const Folder folder = simple_life();
    const std::vector<app::LifeYear> before = folder.read().steps[0].years;
    for (const std::string& kind : app::decision_templates()) {
        CHECK(app::add_decision(folder.path, kind, kind));
    }
    for (const std::string& kind : app::decision_templates()) {
        CHECK(folder.decision(kind, "on", "0"));
    }
    CHECK_FALSE(app::add_decision(folder.path, "Have kids", "Have kids"));
    CHECK_FALSE(app::add_decision(folder.path, "Win the lottery", "Luck"));
    CHECK(folder.read().decisions.size() == app::decision_templates().size());
    REQUIRE(app::delete_decision(folder.path, "Retire / FI"));
    CHECK(folder.read().steps.back().years.back().net_worth == before.back().net_worth);
    add_retirement(folder, "Retire / FI");
    CHECK(folder.decision("Retire / FI", "from_age", "40"));
    CHECK(folder.read().steps.back().years.back().invested_today == Money{-4'550'000});
    CHECK_FALSE(folder.decision("Missing", "from_age", "30"));
    CHECK_FALSE(folder.decision("Have kids", "set:luck", "1"));
    CHECK_FALSE(folder.decision("Have kids", "from_age", "30.5"));
    CHECK_FALSE(folder.base("growth", "1000"));
    CHECK_FALSE(folder.base("pay", "lots"));
    CHECK_FALSE(app::rename_decision(folder.path, "Have kids", "Pay more rent"));
    REQUIRE(app::rename_decision(folder.path, "Have kids", "Two kids"));
    CHECK(folder.read().decisions[6].name == "Two kids");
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
    CHECK(years[1].housing_today == Money{2'794'022});
    CHECK(years[1].costs_today == Money{2'794'022});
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

TEST_CASE("family help pays what is due at once, then lowers the mortgage, and never pays more than the home costs") {
    const Folder folder;
    for (const auto& [item, value] : std::vector<std::pair<std::string, std::string>>{
             {"current_age", "30"}, {"end_age", "40"}, {"growth", "0"}, {"raise", "0"}, {"start", "1000000"}}) {
        CHECK(folder.base(item, value));
    }
    REQUIRE(app::add_decision(folder.path, "Something else", "Home"));
    for (const auto& [item, value] : std::vector<std::pair<std::string, std::string>>{
             {"from_age", "31"}, {"asset_price", "600000"}, {"asset_down", "20"}, {"asset_rate", "0"}}) {
        CHECK(folder.decision("Home", item, value));
    }
    const auto bought = [&](const std::string& help) {
        CHECK(folder.decision("Home", "asset_help", help));
        return folder.read().steps[1].years[1];
    };
    CHECK(bought("0").net_worth == Money{88'000'000});
    CHECK(bought("0").housing_today == Money{1'600'000});
    CHECK(bought("50000").net_worth == Money{93'000'000});
    CHECK(bought("50000").housing_today == Money{1'600'000});
    CHECK(bought("300000").net_worth == Money{100'000'000});
    CHECK(bought("300000").housing_today == Money{1'000'000});
    CHECK(bought("300000").assets == Money{30'000'000});
    CHECK(bought("600000").net_worth == Money{100'000'000});
    CHECK(bought("900000").net_worth == Money{100'000'000});
    CHECK(bought("900000").assets == Money{60'000'000});
    CHECK(bought("900000").housing_today == Money{});
    const app::Life life = folder.read();
    REQUIRE(life.without.size() == 1);
    CHECK(life.without[0].decision == "Home");
    CHECK(life.without[0].years.back().net_worth == life.steps[0].years.back().net_worth);
}

TEST_CASE("plans that do not make sense are pointed out, and sensible ones are left alone") {
    const Folder folder;
    for (const auto& [item, value] : std::vector<std::pair<std::string, std::string>>{
             {"current_age", "30"}, {"end_age", "80"}, {"growth", "0"}, {"raise", "0"}, {"creep", "0"},
             {"start", "5000000"}, {"pay", "50000"}, {"expense:Living", "20000"}}) {
        CHECK(folder.base(item, value));
    }
    const auto add = [&](const std::string& name, const std::string& kind, const std::string& age, const std::string& item,
                         const std::string& value) {
        REQUIRE(app::add_decision(folder.path, kind, name));
        CHECK(folder.decision(name, "from_age", age));
        CHECK(folder.decision(name, item, value));
    };
    const auto warned = [&](const std::string& name) {
        for (const app::Decision& decision : folder.read().decisions) {
            if (decision.name == name) {
                return !decision.warning.empty();
            }
        }
        return false;
    };
    add("Teach", "Something else", "31", "set:pay", "40000");
    add("Job", "Something else", "31", "set:pay", "90000");
    CHECK(warned("Teach"));
    CHECK_FALSE(warned("Job"));
    CHECK(folder.decision("Job", "for_years", "5"));
    CHECK_FALSE(warned("Teach"));
    CHECK(folder.decision("Job", "for_years", ""));
    CHECK(folder.decision("Job", "from_age", "35"));
    CHECK_FALSE(warned("Teach"));
    CHECK(folder.decision("Job", "until_age", "34"));
    CHECK(warned("Job"));
    CHECK(folder.decision("Job", "until_age", ""));
    CHECK_FALSE(folder.read().shortfall);
    CHECK(folder.decision("Job", "add:expense:Boat", "82000"));
    CHECK(folder.read().shortfall->first_age == 35);
    CHECK(folder.read().shortfall->worst == Money{1'200'000});
    add("Retire", "Retire / FI", "60", "spending", "100");
    CHECK(folder.read().shortfall->last_age == 59);
    CHECK_FALSE(warned("Retire"));
    CHECK(folder.decision("Teach", "from_age", "65"));
    CHECK(warned("Teach"));
    CHECK(folder.decision("Teach", "on", "0"));
    CHECK_FALSE(warned("Teach"));
    add("First", "Buy a home", "40", "asset_price", "100000");
    add("Second", "Buy a home", "45", "asset_price", "100000");
    CHECK_FALSE(warned("First"));
    CHECK(warned("Second"));
    add("Benefits", "Social Security", "60", "add:pay", "10000");
    CHECK(warned("Benefits"));
    CHECK(folder.decision("Benefits", "from_age", "62"));
    CHECK_FALSE(warned("Benefits"));
}

TEST_CASE("retiring invests more cautiously, but never expects more growth than now") {
    const Folder folder;
    CHECK(folder.base("current_age", "50"));
    CHECK(folder.base("growth", "8"));
    add_retirement(folder, "Retire");
    const auto growth = [&] {
        for (const app::LifeValue& effect : folder.read().decisions[0].effects) {
            if (effect.item == "set:growth") {
                return effect.value;
            }
        }
        return std::int64_t{-1};
    };
    CHECK(growth() == 610);
    CHECK(folder.base("growth", "5"));
    CHECK(growth() == 500);
    CHECK(folder.decision("Retire", "set:growth", "4"));
    CHECK(growth() == 400);
    const std::vector<std::string> kinds = app::decision_templates();
    CHECK(std::find(kinds.begin(), kinds.end(), "Invest more cautiously") == kinds.end());
    CHECK(kinds.size() == 11);
}

TEST_CASE("a job lasts until the next one or retiring, and never comes back") {
    const Folder folder;
    for (const auto& [item, value] : std::vector<std::pair<std::string, std::string>>{
             {"current_age", "30"}, {"end_age", "70"}, {"growth", "0"}, {"raise", "0"}, {"creep", "0"},
             {"start", "5000000"}, {"pay", "50000"}}) {
        CHECK(folder.base(item, value));
    }
    REQUIRE(app::add_decision(folder.path, "Become a teacher", "Teach"));
    REQUIRE(app::add_decision(folder.path, "Change jobs", "Job"));
    add_retirement(folder, "Retire");
    REQUIRE(app::add_decision(folder.path, "Something else", "Break"));
    for (const auto& [name, item, value] : std::vector<std::tuple<std::string, std::string, std::string>>{
             {"Teach", "from_age", "40"}, {"Teach", "set:pay", "60000"}, {"Teach", "until_age", "45"},
             {"Job", "from_age", "31"}, {"Job", "set:pay", "200000"}, {"Job", "for_years", "2"},
             {"Break", "from_age", "42"}, {"Break", "set:pay", "0"}, {"Break", "for_years", "1"}, {"Teach", "pay_steps", "0"}, {"Teach", "pension", "0"}}) {
        CHECK(folder.decision(name, item, value));
    }
    const app::Life life = folder.read();
    const auto pay = [&](int age) { return life.steps.back().years[static_cast<std::size_t>(age - 30)].pay_today; };
    CHECK(pay(30) == Money{5'000'000});
    CHECK(pay(39) == Money{20'000'000});
    CHECK(pay(41) == Money{6'000'000});
    CHECK(pay(42) == Money{});
    CHECK(pay(43) == Money{6'000'000});
    CHECK(pay(59) == Money{6'000'000});
    CHECK(pay(60) == Money{});
    CHECK(life.decisions[1].until_decision == "Teach");
    CHECK(life.decisions[0].until_decision == "Retire");
    CHECK_FALSE(life.decisions[3].is_job);
}

TEST_CASE("the crash bet falls once, in the year work stops") {
    const Folder folder;
    for (const auto& [item, value] : std::vector<std::pair<std::string, std::string>>{
             {"current_age", "58"}, {"end_age", "65"}, {"growth", "0"}, {"raise", "0"}, {"creep", "0"},
             {"start", "1000000"}, {"pay", "0"}, {"crash", "40"}}) {
        CHECK(folder.base(item, value));
    }
    CHECK(folder.base("wrong_crash", "1"));
    add_retirement(folder, "Retire");
    CHECK(folder.decision("Retire", "health_until_65", "0"));
    const app::Life life = folder.read();
    REQUIRE(life.risks.as_ticked);
    const std::vector<app::LifeYear>& struck = life.risks.as_ticked->steps.back().years;
    CHECK(struck[1].net_worth_today == Money{100'000'000});
    CHECK(struck[2].net_worth_today == Money{60'000'000});
    CHECK(struck[7].net_worth_today == Money{60'000'000});
    CHECK(life.steps.back().years[7].net_worth_today == Money{100'000'000});
}

TEST_CASE("daycare, school and college follow the age of each of two kids") {
    const Folder folder;
    for (const auto& [item, value] : std::vector<std::pair<std::string, std::string>>{
             {"current_age", "30"}, {"end_age", "60"}, {"growth", "0"}, {"raise", "0"}, {"creep", "0"},
             {"start", "5000000"}, {"pay", "100000"}}) {
        CHECK(folder.base(item, value));
    }
    REQUIRE(app::add_decision(folder.path, "Something else", "Kids"));
    for (const auto& [item, value] : std::vector<std::pair<std::string, std::string>>{
             {"from_age", "32"}, {"kids_daycare", "20000"}, {"kids_school", "5000"}, {"kids_college", "30000"}}) {
        CHECK(folder.decision("Kids", item, value));
    }
    const app::Life life = folder.read();
    const auto costs = [&](int age) { return life.steps.back().years[static_cast<std::size_t>(age - 30)].costs_today.cents / 100; };
    CHECK(costs(31) == 0);
    CHECK(costs(32) == 20'000);
    CHECK(costs(34) == 40'000);
    CHECK(costs(36) == 25'000);
    CHECK(costs(38) == 10'000);
    CHECK(costs(50) == 35'000);
    CHECK(costs(52) == 60'000);
    CHECK(costs(54) == 30'000);
    CHECK(costs(55) == 30'000);
    CHECK(costs(56) == 0);
    CHECK(life.decisions[0].warning.empty());
    CHECK(folder.decision("Kids", "kids_tuition", "11000"));
    const app::Life paying = folder.read();
    CHECK(paying.steps.back().years[5].costs_today == Money{4'000'000});
    CHECK(paying.steps.back().years[8].costs_today == Money{3'200'000});
    CHECK(paying.steps.back().years[20].costs_today == Money{4'600'000});
    CHECK(paying.steps.back().years[22].costs_today == Money{6'000'000});
    CHECK(folder.decision("Kids", "for_years", "22"));
    CHECK_FALSE(folder.read().decisions[0].warning.empty());
    CHECK(folder.decision("Kids", "for_years", "24"));
    CHECK(folder.read().decisions[0].warning.empty());
}

TEST_CASE("a partner keeps working after I retire, and stops at their own age") {
    const Folder folder;
    for (const auto& [item, value] : std::vector<std::pair<std::string, std::string>>{
             {"current_age", "30"}, {"end_age", "70"}, {"growth", "0"}, {"raise", "0"}, {"creep", "0"},
             {"start", "1000000"}, {"comp", "100000"}, {"expense:Food", "20000"}, {"expense:Rent / owning", "30000"}}) {
        CHECK(folder.base(item, value));
    }
    REQUIRE(app::add_decision(folder.path, "Get married", "Marry"));
    add_retirement(folder, "Retire");
    CHECK(folder.decision("Retire", "from_age", "50"));
    CHECK(folder.decision("Marry", "partner_comp", "80000"));
    CHECK(folder.decision("Marry", "partner_until", "55"));
    const app::Life life = folder.read();
    const auto year = [&](int age) { return life.steps.back().years[static_cast<std::size_t>(age - 30)]; };
    const app::PayRules rules{false, 0.06, 0.06};
    const Money alone = app::paycheck(Money{10'000'000}, rules).take_home;
    CHECK(year(31).pay_today == alone);
    CHECK(year(32).pay_today == alone + app::partner_adds(Money{10'000'000}, Money{8'000'000}, rules).take_home);
    CHECK(year(32).contributed_today == year(31).contributed_today + Money{960'000});
    CHECK(year(32).costs_today == year(31).costs_today + Money{1'000'000});
    CHECK(year(31).partner_today == Money{});
    CHECK(year(32).partner_today == app::paycheck(Money{8'000'000}, rules).take_home);
    CHECK(year(50).partner_today == year(32).partner_today);
    CHECK(year(55).partner_today == Money{});
    CHECK(year(50).pay_today == app::partner_adds(Money{}, Money{8'000'000}, rules).take_home);
    CHECK(year(54).pay_today == year(50).pay_today);
    CHECK(year(55).pay_today == Money{});
    CHECK(life.decisions[0].warning.empty());
    CHECK(life.decisions[1].warning.empty());
    CHECK(folder.decision("Marry", "partner_until", "31"));
    CHECK_FALSE(folder.read().decisions[0].warning.empty());
}

TEST_CASE("a partner's jobs start and stop on their own, whatever mine do") {
    const Folder folder;
    for (const auto& [item, value] : std::vector<std::pair<std::string, std::string>>{
             {"current_age", "30"}, {"end_age", "70"}, {"growth", "0"}, {"raise", "0"}, {"creep", "0"}, {"start", "5000000"},
             {"comp", "200000"}, {"expense:Food", "20000"}}) {
        CHECK(folder.base(item, value));
    }
    REQUIRE(app::add_decision(folder.path, "Get married", "Marry"));
    REQUIRE(app::add_decision(folder.path, "Partner changes jobs", "Back to work"));
    REQUIRE(app::add_decision(folder.path, "Partner changes jobs", "Promotion"));
    CHECK(folder.decision("Marry", "partner_comp", "80000"));
    CHECK(folder.decision("Marry", "partner_until", "35"));
    CHECK(folder.decision("Back to work", "from_age", "40"));
    CHECK(folder.decision("Promotion", "from_age", "50"));
    CHECK(folder.decision("Promotion", "partner_pay", "150000"));
    CHECK(folder.decision("Promotion", "partner_until", "60"));
    const app::PayRules rules{false, 0.06, 0.06};
    const auto partner = [&](int age) { return folder.read().steps.back().years[static_cast<std::size_t>(age - 30)].partner_today; };
    const auto keeps = [&](std::int64_t dollars) { return app::paycheck(Money{dollars * 100}, rules).take_home; };
    CHECK(partner(31) == Money{});
    CHECK(partner(34) == keeps(80'000));
    CHECK(partner(35) == Money{});
    CHECK(partner(39) == Money{});
    CHECK(partner(40) == keeps(80'000));
    CHECK(partner(49) == keeps(80'000));
    CHECK(partner(50) == keeps(150'000));
    CHECK(partner(60) == Money{});
    CHECK(folder.read().decisions[2].warning.empty());
    CHECK_FALSE(folder.read().mistake);
    CHECK(folder.decision("Promotion", "from_age", "31"));
    CHECK_FALSE(folder.read().decisions[2].warning.empty());
}

TEST_CASE("a decision is compared with the year before it, and its defaults build on that") {
    const Folder folder;
    for (const auto& [item, value] : std::vector<std::pair<std::string, std::string>>{
             {"current_age", "30"}, {"end_age", "80"}, {"growth", "0"}, {"raise", "0"}, {"creep", "0"}, {"start", "5000000"},
             {"comp", "100000"}, {"expense:Gym", "1000"}, {"expense:Rent / owning", "30000"}}) {
        CHECK(folder.base(item, value));
    }
    REQUIRE(app::add_decision(folder.path, "Buy a home", "Home"));
    REQUIRE(app::add_decision(folder.path, "Have kids", "Kids"));
    REQUIRE(app::add_decision(folder.path, "Change jobs", "Second"));
    REQUIRE(app::add_decision(folder.path, "Change jobs", "First"));
    CHECK(folder.decision("Home", "from_age", "36"));
    CHECK(folder.decision("Kids", "from_age", "35"));
    CHECK(folder.decision("Kids", "set:expense:Rent / owning", "100000"));
    CHECK(folder.decision("Kids", "set:expense:Gym", "4000"));
    CHECK(folder.decision("First", "from_age", "32"));
    CHECK(folder.decision("First", "comp", "300000"));
    CHECK(folder.decision("Second", "from_age", "40"));
    CHECK(folder.decision("Second", "set:expense:Gym", ""));
    CHECK(app::set_life(folder.path, "default", "Second", "set:expense:Gym", ""));
    CHECK(folder.decision("Second", "set:expense:Gym", ""));
    const auto entry = [&](std::size_t index, const std::string& item) {
        for (const app::LifeValue& change : folder.read().decisions[index].effects) {
            if (change.item == item) {
                return change;
            }
        }
        return app::LifeValue{};
    };
    CHECK(entry(0, "set:expense:Rent / owning").before == 10'000'000);
    CHECK(entry(1, "set:expense:Rent / owning").before == 3'000'000);
    CHECK(entry(1, "set:expense:Gym").before == 100'000);
    CHECK(entry(2, "comp").before == 30'000'000);
    CHECK(entry(2, "comp").value == 30'000'000);
    CHECK(entry(2, "set:pay").value == entry(3, "set:pay").value);
    CHECK(entry(2, "set:expense:Gym").before == 400'000);
    CHECK(entry(2, "set:expense:Gym").value == 400'000);
    CHECK(entry(3, "comp").before == 10'000'000);
    CHECK(folder.decision("First", "on", "0"));
    CHECK(entry(2, "comp").value == 10'000'000);
    CHECK_FALSE(folder.read().mistake);
}

TEST_CASE("marrying keeps the rent you had by then until you type one for two") {
    const Folder folder;
    for (const auto& [item, value] : std::vector<std::pair<std::string, std::string>>{
             {"current_age", "30"}, {"end_age", "60"}, {"growth", "0"}, {"raise", "0"}, {"creep", "0"}, {"start", "5000000"},
             {"comp", "200000"}, {"expense:Rent / owning", "24000"}}) {
        CHECK(folder.base(item, value));
    }
    REQUIRE(app::add_decision(folder.path, "Pay more rent", "Nicer place"));
    REQUIRE(app::add_decision(folder.path, "Get married", "Marry"));
    CHECK(folder.decision("Nicer place", "from_age", "31"));
    CHECK(folder.decision("Nicer place", "set:expense:Rent / owning", "40000"));
    CHECK(folder.decision("Marry", "from_age", "33"));
    const auto rent = [&](int age) { return folder.read().steps.back().years[static_cast<std::size_t>(age - 30)].housing_today; };
    CHECK(rent(32) == Money{4'000'000});
    CHECK(rent(33) == Money{4'000'000});
    CHECK(folder.decision("Marry", "set:expense:Rent / owning", "60000"));
    CHECK(rent(32) == Money{4'000'000});
    CHECK(rent(33) == Money{6'000'000});
    CHECK_FALSE(folder.read().mistake);
}

TEST_CASE("every stage lists where the money comes from") {
    const Folder folder;
    for (const auto& [item, value] : std::vector<std::pair<std::string, std::string>>{
             {"current_age", "30"}, {"end_age", "80"}, {"growth", "0"}, {"raise", "0"}, {"creep", "0"}, {"start", "5000000"},
             {"comp", "200000"}, {"expense:Food", "20000"}}) {
        CHECK(folder.base(item, value));
    }
    REQUIRE(app::add_decision(folder.path, "Get married", "Marry"));
    REQUIRE(app::add_decision(folder.path, "Social Security", "Benefits"));
    REQUIRE(app::add_decision(folder.path, "Retire / FI", "Retire"));
    REQUIRE(app::add_decision(folder.path, "Something else", "Side job"));
    CHECK(folder.decision("Marry", "from_age", "33"));
    CHECK(folder.decision("Marry", "partner_until", "50"));
    CHECK(folder.decision("Benefits", "from_age", "67"));
    CHECK(folder.decision("Retire", "from_age", "60"));
    CHECK(folder.decision("Side job", "from_age", "40"));
    CHECK(folder.decision("Side job", "until_age", "45"));
    CHECK(folder.decision("Side job", "add:pay", "5000"));
    const app::Life life = folder.read();
    const auto items = [&](int age) {
        std::vector<std::string> found;
        for (const app::Stage& stage : life.stages) {
            if (age < stage.first_age || age > stage.last_age) {
                continue;
            }
            Money total;
            for (const app::BudgetLine& line : stage.income) {
                found.push_back(line.item);
                total = total + line.amount;
            }
            CHECK(std::abs((total - stage.own_pay - stage.partner_pay).cents) <= 10);
        }
        return found;
    };
    using Items = std::vector<std::string>;
    CHECK(items(30) == Items{"pay"});
    CHECK(items(33) == Items{"pay", "partner_pay", "tax_saved"});
    CHECK(items(42) == Items{"pay", "extra", "partner_pay", "tax_saved"});
    CHECK(items(61) == Items{});
    CHECK(items(70) == Items{"benefit", "partner_benefit"});
    CHECK_FALSE(life.mistake);
}

TEST_CASE("a partner's savings join yours once, the year you marry, in today's money") {
    const Folder folder;
    for (const auto& [item, value] : std::vector<std::pair<std::string, std::string>>{
             {"current_age", "30"}, {"end_age", "40"}, {"growth", "0"}, {"raise", "3"}, {"creep", "0"}, {"start", "100000"}, {"comp", "100000"}}) {
        CHECK(folder.base(item, value));
    }
    REQUIRE(app::add_decision(folder.path, "Get married", "Marry"));
    CHECK(folder.decision("Marry", "from_age", "33"));
    const auto worth = [&](int age) { return folder.read().steps.back().years[static_cast<std::size_t>(age - 30)].net_worth_today.cents; };
    const std::int64_t before = worth(32);
    const std::int64_t alone = worth(33);
    CHECK(folder.decision("Marry", "partner_savings", "300000"));
    CHECK(worth(32) == before);
    CHECK(std::abs(worth(33) - alone - 30'000'000) <= 2);
    CHECK_FALSE(folder.read().mistake);
    CHECK(folder.decision("Marry", "partner_savings", ""));
    CHECK(worth(33) == alone);
}

TEST_CASE("marrying starts a budget for two, which later budgets build on, and every stage lists its costs") {
    const Folder folder;
    for (const auto& [item, value] : std::vector<std::pair<std::string, std::string>>{
             {"current_age", "30"}, {"end_age", "80"}, {"growth", "0"}, {"raise", "0"}, {"creep", "0"}, {"start", "5000000"},
             {"comp", "200000"}, {"expense:Everything else", "20000"}, {"expense:Dining out", "10000"}, {"expense:Rent / owning", "30000"}}) {
        CHECK(folder.base(item, value));
    }
    REQUIRE(app::add_decision(folder.path, "Get married", "Marry"));
    REQUIRE(app::add_decision(folder.path, "Have kids", "Kids"));
    REQUIRE(app::add_decision(folder.path, "Retire / FI", "Retire"));
    CHECK(folder.decision("Marry", "from_age", "33"));
    CHECK(folder.decision("Kids", "from_age", "32"));
    CHECK(folder.decision("Retire", "from_age", "70"));
    CHECK(folder.decision("Retire", "set:expense:Dining out", ""));
    const auto cost = [&](int age, const std::string& item) {
        for (const app::Stage& stage : folder.read().stages) {
            for (const app::BudgetLine& line : stage.budget) {
                if (age >= stage.first_age && age <= stage.last_age && line.item == item) {
                    return line;
                }
            }
        }
        return app::BudgetLine{};
    };
    CHECK(cost(30, "expense:Dining out").amount == Money{1'000'000});
    CHECK(cost(30, "expense:Dining out").source.empty());
    CHECK(cost(33, "expense:Dining out").amount == Money{1'500'000});
    CHECK(cost(33, "expense:Dining out").source == "Marry");
    CHECK(cost(33, "expense:Everything else").source == "Kids");
    CHECK(folder.base("expense:Groceries", "1000"));
    CHECK(app::set_life(folder.path, "default", "Marry", "set:expense:Groceries", ""));
    CHECK(folder.decision("Marry", "set:expense:Groceries", ""));
    CHECK(cost(60, "expense:Groceries").amount == Money{880'000});
    CHECK(folder.base("expense:Groceries", "9000"));
    CHECK(cost(60, "expense:Groceries").amount == Money{1'350'000});
    CHECK(cost(33, "kids_daycare").source == "Kids");
    CHECK(cost(60, "expense:Everything else").amount == Money{3'000'000});
    CHECK(cost(60, "expense:Everything else").source == "Marry");
    CHECK(cost(70, "expense:Dining out").amount == Money{1'500'000});
    CHECK(cost(70, "expense:Dining out").source == "Retire");
    CHECK(folder.decision("Kids", "from_age", "34"));
    CHECK(cost(34, "expense:Everything else").amount == Money{3'960'000});
    const app::Life life = folder.read();
    int next = 30;
    for (const app::Stage& stage : life.stages) {
        CHECK(stage.first_age == next);
        next = stage.last_age + 1;
        Money total;
        for (const app::BudgetLine& line : stage.budget) {
            total = total + line.amount;
        }
        CHECK(std::abs((total - life.steps.back().years[static_cast<std::size_t>(stage.first_age - 30)].costs_today).cents) <= 20);
    }
    CHECK(next == 81);
    CHECK_FALSE(life.mistake);
}

TEST_CASE("paying more rent starts from a typical rent, never below today's, until kids or a home change it") {
    const Folder folder;
    for (const auto& [item, value] : std::vector<std::pair<std::string, std::string>>{
             {"current_age", "30"}, {"end_age", "50"}, {"growth", "0"}, {"raise", "0"}, {"creep", "0"},
             {"pay", "200000"}, {"expense:Rent / owning", "24000"}}) {
        CHECK(folder.base(item, value));
    }
    REQUIRE(app::add_decision(folder.path, "Have kids", "Kids"));
    REQUIRE(app::add_decision(folder.path, "Pay more rent", "Rent"));
    CHECK(folder.decision("Rent", "from_age", "31"));
    CHECK(folder.decision("Kids", "from_age", "35"));
    const auto rent = [&](std::size_t year) { return folder.read().steps.back().years[year].housing_today; };
    CHECK(rent(0) == Money{2'400'000});
    CHECK(rent(1) == Money{4'740'000});
    CHECK(rent(4) == Money{4'740'000});
    CHECK(rent(5) == Money{8'040'000});
    CHECK(folder.base("expense:Rent / owning", "60000"));
    CHECK(rent(1) == Money{6'000'000});
}

TEST_CASE("amounts that can't be right are refused, and odd timing is pointed out") {
    const Folder folder;
    CHECK(folder.base("current_age", "30"));
    REQUIRE(app::add_decision(folder.path, "Buy a home", "Home"));
    REQUIRE(app::add_decision(folder.path, "Something else", "Trip"));
    CHECK_FALSE(folder.base("comp", "-5"));
    CHECK_FALSE(folder.base("expense:Food", "-5"));
    CHECK_FALSE(folder.base("comp", "3000000000"));
    CHECK_FALSE(folder.base("growth", "80"));
    CHECK_FALSE(folder.base("tax_drag", "-1"));
    CHECK_FALSE(folder.decision("Home", "asset_down", "120"));
    CHECK_FALSE(folder.decision("Home", "asset_price", "-1"));
    CHECK_FALSE(folder.decision("Trip", "set:growth", "80"));
    CHECK(folder.decision("Trip", "one_off", "-5000"));
    CHECK(folder.decision("Trip", "add:pay", "-100"));
    CHECK(folder.base("growth", "8"));
    const auto warning = [&](std::size_t index) { return folder.read().decisions[index].warning; };
    CHECK(warning(0).empty());
    CHECK(warning(1).empty());
    CHECK(folder.decision("Trip", "from_age", "20"));
    CHECK_FALSE(warning(1).empty());
    CHECK(folder.decision("Trip", "from_age", "31"));
    CHECK(folder.decision("Trip", "until_decision", "Home"));
    CHECK(folder.decision("Home", "from_age", "35"));
    CHECK(warning(1).empty());
    CHECK(folder.decision("Home", "on", "0"));
    CHECK_FALSE(warning(1).empty());
    CHECK(folder.decision("Home", "on", "1"));
    CHECK(folder.decision("Home", "until_age", "50"));
    CHECK_FALSE(warning(0).empty());
}

TEST_CASE("retiring has its own budget, which waits for the kids' costs to end") {
    const Folder folder;
    for (const auto& [item, value] : std::vector<std::pair<std::string, std::string>>{
             {"current_age", "50"}, {"end_age", "70"}, {"growth", "0"}, {"raise", "0"}, {"creep", "2"}, {"pay", "200000"},
             {"start", "9000000"}, {"expense:Rent / owning", "24000"}, {"expense:Vacation", "4000"}, {"expense:Food", "10000"}}) {
        CHECK(folder.base(item, value));
    }
    REQUIRE(app::add_decision(folder.path, "Retire / FI", "Retire"));
    CHECK(folder.decision("Retire", "from_age", "60"));
    CHECK(folder.decision("Retire", "health_until_65", "0"));
    CHECK(folder.decision("Retire", "spending", "100"));
    const auto year = [&](int age) { return folder.read().steps.back().years[static_cast<std::size_t>(age - 50)]; };
    CHECK(year(60).housing_today == Money{6'600'000});
    CHECK(std::abs(year(60).costs_today.cents - 6'600'000 - 2'400'000 - 1'218'994) <= 1);
    CHECK(folder.decision("Retire", "set:expense:Food", ""));
    CHECK(std::abs(year(60).costs_today.cents - 6'600'000 - 2'400'000 - 1'218'994) <= 1);
    REQUIRE(app::add_decision(folder.path, "Have kids", "Kids"));
    CHECK(folder.decision("Kids", "from_age", "51"));
    CHECK(folder.decision("Kids", "for_years", "12"));
    CHECK(std::abs(year(62).housing_today.cents - std::llround(8'040'000 * std::pow(1.02, 9))) <= 1);
    CHECK(year(63).housing_today == Money{6'600'000});
    CHECK_FALSE(folder.read().mistake);
}

TEST_CASE("rent never comes on top of a home, whichever decision starts first") {
    const Folder folder;
    for (const auto& [item, value] : std::vector<std::pair<std::string, std::string>>{
             {"current_age", "30"}, {"end_age", "60"}, {"growth", "5"}, {"raise", "0"}, {"creep", "0"},
             {"start", "1000000"}, {"pay", "200000"}, {"expense:Rent / owning", "30000"}, {"expense:Food", "10000"}}) {
        CHECK(folder.base(item, value));
    }
    REQUIRE(app::add_decision(folder.path, "Something else", "Home"));
    CHECK(folder.decision("Home", "from_age", "35"));
    CHECK(folder.decision("Home", "asset_price", "500000"));
    CHECK(folder.decision("Home", "set:expense:Rent / owning", "10000"));
    REQUIRE(app::add_decision(folder.path, "Something else", "Kids"));
    CHECK(folder.decision("Kids", "set:expense:Rent / owning", "60000"));
    CHECK(folder.decision("Kids", "add:expense:Food", "20000"));
    Money before{-1};
    for (int age = 31; age <= 45; ++age) {
        CHECK(folder.decision("Kids", "from_age", std::to_string(age)));
        CHECK(folder.decision("Kids", "until_age", std::to_string(age + 10)));
        const std::vector<app::LifeYear> years = folder.read().steps.back().years;
        CHECK(years[4].housing_today == Money{age <= 34 ? 6'000'000 : 3'000'000});
        CHECK(years[5].housing_today == Money{1'000'000});
        CHECK(years[16].housing_today == Money{1'000'000});
        CHECK(before < years.back().net_worth);
        before = years.back().net_worth;
    }
}

TEST_CASE("the earliest age to retire is the first where money lasts, given the rest of the path") {
    const Folder folder;
    for (const auto& [item, value] : std::vector<std::pair<std::string, std::string>>{
             {"current_age", "75"}, {"end_age", "80"}, {"growth", "0"}, {"raise", "0"}, {"start", "0"}, {"pay", "30000"},
             {"expense:Living", "10000"}}) {
        CHECK(folder.base(item, value));
    }
    add_retirement(folder, "Retire");
    CHECK(folder.decision("Retire", "from_age", "90"));
    CHECK(app::set_life(folder.path, "default", "Retire", "health_until_65", ""));
    CHECK(app::set_life(folder.path, "default", "Retire", "spending", ""));
    CHECK(folder.read().decisions[0].earliest == 82);
    REQUIRE(app::add_decision(folder.path, "Social Security", "Benefits"));
    CHECK(folder.decision("Benefits", "from_age", "85"));
    CHECK(folder.decision("Benefits", "add:pay", "4000"));
    CHECK(folder.read().decisions[0].earliest == 81);
    CHECK_FALSE(folder.read().decisions[1].earliest);
    CHECK(folder.decision("Benefits", "on", "0"));
    REQUIRE(app::add_decision(folder.path, "Change jobs", "Teach"));
    CHECK(folder.decision("Teach", "from_age", "80"));
    CHECK(folder.decision("Teach", "set:pay", "15000"));
    CHECK(folder.read().decisions[0].earliest == 84);
    CHECK(folder.decision("Teach", "set:pay", "0"));
    CHECK_FALSE(folder.read().decisions[0].earliest);
    CHECK(folder.decision("Teach", "on", "0"));
    CHECK(folder.decision("Retire", "on", "0"));
    CHECK(folder.read().decisions[0].earliest == 82);
}

TEST_CASE("retirement accounts are spent last, and lose tax and a penalty before 60") {
    Folder folder;
    folder.retirement = Money{6'000'000};
    for (const auto& [item, value] : std::vector<std::pair<std::string, std::string>>{
             {"current_age", "58"}, {"end_age", "61"}, {"growth", "0"}, {"raise", "0"}, {"withdraw_tax", "10"},
             {"expense:Living", "50000"}}) {
        CHECK(folder.base(item, value));
    }
    std::vector<app::LifeYear> years = folder.read().steps[0].years;
    CHECK(years[1].net_worth == Money{4'750'000});
    CHECK(folder.base("current_age", "60"));
    CHECK(folder.base("end_age", "62"));
    years = folder.read().steps[0].years;
    CHECK(years[1].net_worth == Money{6'000'000 - 1'111'111});
    CHECK(folder.read().steps[0].runs_out == 62);
    CHECK(folder.base("expense:Living", "0"));
    CHECK(folder.base("growth", "10"));
    CHECK(folder.base("tax_drag", "50"));
    CHECK(folder.read().steps[0].years[1].net_worth == Money{6'600'000 + 4'200'000});
}

TEST_CASE("spending creeps up while there is pay, from the year each cost was set") {
    const Folder folder;
    for (const auto& [item, value] : std::vector<std::pair<std::string, std::string>>{
             {"current_age", "30"}, {"end_age", "34"}, {"raise", "0"}, {"pay", "50000"}, {"creep", "10"},
             {"expense:Rent", "10000"}, {"expense:Fun", "10000"}}) {
        CHECK(folder.base(item, value));
    }
    REQUIRE(app::add_decision(folder.path, "Something else", "Move"));
    CHECK(folder.decision("Move", "from_age", "31"));
    CHECK(folder.decision("Move", "set:expense:Rent", "20000"));
    add_retirement(folder, "Retire");
    CHECK(folder.decision("Retire", "from_age", "32"));
    CHECK(folder.decision("Retire", "health_until_65", "5000"));
    CHECK(folder.decision("Retire", "spending", "100"));
    const std::vector<app::LifeYear> years = folder.read().steps[2].years;
    CHECK(years[0].invested == Money{3'000'000});
    CHECK(years[1].invested == Money{1'900'000});
    CHECK(years[2].invested == Money{-3'910'000});
    CHECK(years[4].invested == Money{-3'910'000});
    CHECK(folder.base("current_age", "64"));
    CHECK(folder.base("end_age", "66"));
    CHECK(folder.read().steps[2].years[0].invested == Money{-3'500'000});
    CHECK(folder.read().steps[2].years[1].invested == Money{-3'000'000});
}

TEST_CASE("every budget cost grows with prices and creep, whoever set it") {
    const Folder folder;
    for (const auto& [item, value] : std::vector<std::pair<std::string, std::string>>{
             {"current_age", "30"}, {"end_age", "50"}, {"raise", "3"}, {"creep", "1"}, {"pay", "100000"}, {"expense:Food", "10000"},
             {"expense:Fun", "5000"}}) {
        CHECK(folder.base(item, value));
    }
    REQUIRE(app::add_decision(folder.path, "Something else", "Upgrade"));
    CHECK(folder.decision("Upgrade", "from_age", "35"));
    CHECK(folder.decision("Upgrade", "set:expense:Food", "20000"));
    CHECK(folder.decision("Upgrade", "add:expense:Dog", "1000"));
    const app::Life life = folder.read();
    const auto cost = [&](const std::string& item, int age) {
        const app::LifeYear& year = life.steps.back().years[static_cast<std::size_t>(age - 30)];
        for (const app::BudgetLine& line : year.budget) {
            if (line.item == item) {
                return static_cast<double>(line.amount.cents) * year.prices / 100.0;
            }
        }
        return 0.0;
    };
    CHECK(std::abs(cost("expense:Food", 34) - 10'000 * std::pow(1.03 * 1.01, 4)) < 1.0);
    CHECK(std::abs(cost("expense:Food", 45) - 20'000 * std::pow(1.03, 15) * std::pow(1.01, 10)) < 1.0);
    CHECK(std::abs(cost("expense:Fun", 45) - 5'000 * std::pow(1.03 * 1.01, 15)) < 1.0);
    CHECK(std::abs(cost("expense:Dog", 45) - 1'000 * std::pow(1.03, 15) * std::pow(1.01, 10)) < 1.0);
    CHECK_FALSE(life.mistake);
}

namespace {

Folder working_life() {
    Folder folder;
    for (const auto& [item, value] : std::vector<std::pair<std::string, std::string>>{
             {"current_age", "30"}, {"end_age", "80"}, {"growth", "0"}, {"raise", "0"}, {"start", "0"}, {"comp", "150000"},
             {"expense:Living", "40000"}}) {
        CHECK(folder.base(item, value));
    }
    REQUIRE(app::add_decision(folder.path, "Change jobs", "Big job"));
    CHECK(folder.decision("Big job", "from_age", "32"));
    CHECK(folder.decision("Big job", "comp", "500000"));
    REQUIRE(app::add_decision(folder.path, "Become a teacher", "Teach"));
    CHECK(folder.decision("Teach", "from_age", "40"));
    CHECK(folder.decision("Teach", "pay_steps", "0"));
    CHECK(folder.decision("Teach", "pension", "0"));
    add_retirement(folder, "Retire");
    CHECK(folder.decision("Retire", "from_age", "65"));
    return folder;
}

const app::Decision& named(const app::Life& life, const std::string& name) {
    return *std::find_if(life.decisions.begin(), life.decisions.end(), [&](const app::Decision& decision) { return decision.name == name; });
}

}

TEST_CASE("a decision can start once enough is saved, and moves when saving gets slower") {
    const Folder folder = working_life();
    CHECK(folder.decision("Teach", "from_savings", "1000000"));
    const app::Life rich = folder.read();
    const int start = *named(rich, "Teach").from_age;
    const std::vector<app::LifeYear>& years = rich.steps.back().years;
    CHECK(years[static_cast<std::size_t>(start - 30)].net_worth_today >= Money{100'000'000});
    CHECK(years[static_cast<std::size_t>(start - 31)].net_worth_today < Money{100'000'000});
    CHECK(named(rich, "Big job").until_decision == "Teach");
    CHECK_FALSE(rich.mistake);

    CHECK(folder.decision("Big job", "on", "0"));
    CHECK(*named(folder.read(), "Teach").from_age > start);
}

TEST_CASE("a job waiting for savings that never come takes no part in the plan") {
    const Folder folder = working_life();
    CHECK(folder.decision("Teach", "from_savings", "900000000"));
    const app::Life waiting = folder.read();
    CHECK(named(waiting, "Teach").is_waiting);
    CHECK_FALSE(named(waiting, "Teach").warning.empty());
    CHECK(named(waiting, "Big job").until_decision == "Retire");
    CHECK(folder.decision("Teach", "on", "0"));
    CHECK(folder.read().steps.back().years.back().net_worth == waiting.steps.back().years.back().net_worth);
    CHECK(app::set_life(folder.path, "default", "Teach", "from_savings", ""));
    CHECK(named(folder.read(), "Teach").from_age == 40);
}

app::Setback setback(const app::Life& life, const std::string& bet) {
    for (const app::Setback& known : life.risks.setbacks) {
        if (known.bet == bet) {
            return known;
        }
    }
    FAIL("no such bet: " << bet);
    return {};
}

void is_same(const app::Life& changed, const app::Outcome& expected) {
    CHECK(changed.steps.back().runs_out == expected.runs_out);
    CHECK(named(changed, "Retire").earliest == expected.earliest);
}

void add_half_pay(const Folder& folder) {
    REQUIRE(app::add_decision(folder.path, "Change jobs", "Half pay"));
    CHECK(folder.decision("Half pay", "from_age", "31"));
    CHECK(folder.decision("Half pay", "comp", "75000"));
}

TEST_CASE("each bet gone wrong is the same as changing the plan by hand") {
    const Folder folder = working_life();
    const app::Life life = folder.read();
    CHECK(life.risks.setbacks.size() == 20);
    CHECK(setback(life, "job_short").age == 35);
    CHECK(setback(life, "job_short").next == "Teach");
    CHECK(setback(life, "job_lost").age == 31);
    CHECK(setback(life, "job_lost").next == "Big job");
    is_same(life, life.risks.together);
    is_same(life, life.risks.with_plan_b);

    CHECK(folder.decision("Teach", "from_age", "35"));
    is_same(folder.read(), setback(life, "job_short").alone);
    CHECK(folder.decision("Teach", "from_age", "40"));
    CHECK(folder.decision("Big job", "from_age", "35"));
    is_same(folder.read(), setback(life, "job_late").alone);
    CHECK(folder.decision("Big job", "from_age", "32"));
    CHECK(folder.decision("Big job", "on", "0"));
    is_same(folder.read(), setback(life, "job_never").alone);
    CHECK(folder.decision("Big job", "on", "1"));
    add_half_pay(folder);
    is_same(folder.read(), setback(life, "job_lost").alone);
}

TEST_CASE("losing a job lasts until the next one, and does nothing once that has started") {
    const Folder folder = working_life();
    CHECK(folder.decision("Big job", "from_age", "36"));
    CHECK(folder.base("bad_lost_age", "33"));
    CHECK(folder.base("bad_lost_pay", "30000"));
    const app::Life life = folder.read();
    CHECK(folder.base("bad_lost_age", "36"));
    const app::Life too_late = folder.read();
    is_same(too_late, setback(too_late, "job_lost").alone);
    REQUIRE(app::add_decision(folder.path, "Change jobs", "Lean years"));
    CHECK(folder.decision("Lean years", "from_age", "33"));
    CHECK(folder.decision("Lean years", "comp", "30000"));
    is_same(folder.read(), setback(life, "job_lost").alone);
}

TEST_CASE("family bets gone wrong are the same as changing the plan by hand") {
    const Folder folder = working_life();
    REQUIRE(app::add_decision(folder.path, "Get married", "Marry"));
    CHECK(folder.decision("Marry", "from_age", "34"));
    CHECK(folder.decision("Marry", "partner_comp", "100000"));
    CHECK(folder.decision("Marry", "partner_savings", "20000"));
    REQUIRE(app::add_decision(folder.path, "Have kids", "Kids"));
    CHECK(folder.decision("Kids", "from_age", "34"));
    CHECK(folder.decision("Kids", "kids_daycare", "30000"));
    CHECK(folder.decision("Kids", "kids_school", "0"));
    CHECK(folder.decision("Kids", "kids_tuition", "0"));
    CHECK(folder.decision("Kids", "kids_college", "40000"));
    const app::Life life = folder.read();
    CHECK(folder.decision("Kids", "from_age", "32"));
    is_same(folder.read(), setback(life, "kids_early").alone);
    CHECK(folder.decision("Kids", "from_age", "34"));
    CHECK(folder.decision("Marry", "partner_comp", "50000"));
    CHECK(folder.decision("Marry", "partner_savings", "10000"));
    is_same(folder.read(), setback(life, "partner").alone);
    CHECK(folder.decision("Marry", "on", "0"));
    is_same(folder.read(), setback(life, "marry_never").alone);
}

TEST_CASE("health and money bets gone wrong are the same as changing the plan by hand") {
    const Folder folder = working_life();
    CHECK(folder.base("growth", "5"));
    CHECK(folder.base("raise", "3"));
    CHECK(folder.base("crash", "30"));
    REQUIRE(app::add_decision(folder.path, "Social Security", "Benefits"));
    CHECK(folder.base("bad_health_age", "50"));
    const app::Life life = folder.read();
    CHECK(folder.decision("Retire", "market_drop", "30"));
    is_same(folder.read(), setback(life, "crash").alone);
    CHECK(folder.decision("Retire", "market_drop", "0"));
    CHECK(folder.base("raise", "5"));
    is_same(folder.read(), setback(life, "inflation").alone);
    CHECK(folder.base("raise", "3"));
    CHECK(folder.decision("Benefits", "on", "0"));
    is_same(folder.read(), setback(life, "benefits").alone);
    CHECK(folder.decision("Benefits", "on", "1"));
    REQUIRE(app::add_decision(folder.path, "One-time money", "Illness"));
    CHECK(folder.decision("Illness", "from_age", "50"));
    CHECK(folder.decision("Illness", "one_off", "-200000"));
    is_same(folder.read(), setback(life, "health").alone);
}

TEST_CASE("the kids bet counts all that kids cost but housing") {
    const Folder folder = working_life();
    REQUIRE(app::add_decision(folder.path, "Have kids", "Kids"));
    CHECK(folder.decision("Kids", "from_age", "34"));
    CHECK(folder.decision("Kids", "kids_daycare", "0"));
    CHECK(folder.decision("Kids", "kids_school", "0"));
    CHECK(folder.decision("Kids", "kids_tuition", "0"));
    CHECK(folder.decision("Kids", "kids_college", "40000"));
    const app::Life life = folder.read();
    std::int64_t living = 0;
    for (const app::LifeValue& cost : named(life, "Kids").effects) {
        const bool is_living = cost.item.starts_with("set:expense:") && cost.item != "set:expense:Rent / owning";
        if (is_living && cost.value > cost.before.value()) {
            living += cost.value - *cost.before;
            CHECK(folder.decision("Kids", cost.item, std::to_string((cost.value + (cost.value - *cost.before) / 2) / 100)));
        }
    }
    CHECK(living > 0);
    CHECK(setback(life, "kids_cost").amount == Money{32'000'000 + living * app::kids_years({})});
    CHECK(folder.decision("Kids", "kids_college", "60000"));
    is_same(folder.read(), setback(life, "kids_cost").alone);
}

TEST_CASE("bets that go right are the same as changing the plan by hand") {
    const Folder folder = working_life();
    CHECK(folder.base("growth", "5"));
    CHECK(folder.base("raise", "3"));
    REQUIRE(app::add_decision(folder.path, "Get married", "Marry"));
    CHECK(folder.decision("Marry", "from_age", "34"));
    CHECK(folder.decision("Marry", "partner_comp", "100000"));
    CHECK(folder.decision("Marry", "partner_savings", "20000"));
    const app::Life life = folder.read();
    CHECK(setback(life, "windfall").is_good);
    CHECK(folder.decision("Big job", "comp", "750000"));
    is_same(folder.read(), setback(life, "job_more").alone);
    CHECK(folder.decision("Big job", "comp", "350000"));
    is_same(folder.read(), setback(life, "job_less").alone);
    CHECK(folder.decision("Big job", "comp", "500000"));
    CHECK(folder.decision("Marry", "partner_comp", "150000"));
    CHECK(folder.decision("Marry", "partner_savings", "30000"));
    is_same(folder.read(), setback(life, "partner_more").alone);
    CHECK(folder.decision("Marry", "partner_comp", "100000"));
    CHECK(folder.decision("Marry", "partner_savings", "20000"));
    CHECK(folder.base("growth", "7"));
    is_same(folder.read(), setback(life, "growth_more").alone);
    CHECK(folder.base("growth", "5"));
    CHECK(folder.base("raise", "2"));
    is_same(folder.read(), setback(life, "inflation_less").alone);
    CHECK(folder.base("raise", "3"));
    REQUIRE(app::add_decision(folder.path, "One-time money", "Windfall"));
    CHECK(folder.decision("Windfall", "from_age", "40"));
    CHECK(folder.decision("Windfall", "one_off", "500000"));
    is_same(folder.read(), setback(life, "windfall").alone);
}

TEST_CASE("what kids cost follows how many there are, and what was typed stays") {
    const Folder folder = working_life();
    CHECK(folder.base("expense:Clothes", "1000"));
    CHECK(folder.base("expense:Groceries", "5000"));
    REQUIRE(app::add_decision(folder.path, "Have kids", "Kids"));
    CHECK(folder.decision("Kids", "from_age", "34"));
    CHECK(folder.decision("Kids", "set:expense:Health", "9000"));
    const auto cost = [&](const std::string& item) { return app::effect(named(folder.read(), "Kids"), "set:expense:" + item) / 100; };
    const auto check = [&](const std::string& count, std::vector<std::int64_t> expected) {
        INFO(count);
        CHECK(folder.decision("Kids", "kids_count", count));
        CHECK(std::vector{cost("Rent / owning"), cost("Groceries"), cost("Clothes") - 1'000, cost("Health")} == expected);
        CHECK_FALSE(folder.read().mistake);
    };
    check("", {80'400, 16'800, 1'800, 9'000});
    check("1", {66'000, 12'800, 900, 9'000});
    check("2", {80'400, 16'800, 1'800, 9'000});
    check("4", {109'200, 24'800, 3'600, 9'000});
    CHECK_FALSE(folder.decision("Kids", "kids_count", "0"));
    CHECK_FALSE(folder.decision("Kids", "kids_count", "9"));
    CHECK(folder.decision("Kids", "kids_count", "3"));
    CHECK(named(folder.read(), "Kids").warning.contains("all your kids finish college at 60"));
}

TEST_CASE("kids raise every cost they touch, without counting any twice") {
    const Folder folder = working_life();
    REQUIRE(app::add_decision(folder.path, "Have kids", "Kids"));
    CHECK(folder.decision("Kids", "from_age", "34"));
    const auto added = [&](const std::string& item) {
        const app::Life life = folder.read();
        const app::LifeValue* cost = app::find_value(named(life, "Kids").effects, "set:expense:" + item);
        return cost == nullptr ? 0 : (cost->value - *cost->before) / 100;
    };
    CHECK(added("Everything else") == 9'600);
    CHECK(added("Clothes") == 0);
    CHECK(folder.base("expense:Clothes", "1000"));
    CHECK(folder.base("expense:Transportation", "2000"));
    CHECK(added("Clothes") == 1'800);
    CHECK(added("Everything else") == 7'800);
    CHECK(added("Transportation") == 2'400);
    CHECK(folder.decision("Kids", "set:expense:Clothes", "5000"));
    CHECK(added("Clothes") == 4'000);
}

TEST_CASE("a family costs the same whether the kids or the wedding come first") {
    const Folder folder = working_life();
    CHECK(folder.base("expense:Clothes", "1000"));
    CHECK(folder.base("expense:Dining out", "6000"));
    REQUIRE(app::add_decision(folder.path, "Get married", "Marry"));
    CHECK(folder.decision("Marry", "from_age", "33"));
    CHECK(app::set_life(folder.path, "default", "Marry", "set:expense:Dining out", ""));
    CHECK(app::set_life(folder.path, "decision", "Marry", "set:expense:Clothes", "2500"));
    REQUIRE(app::add_decision(folder.path, "Have kids", "Kids"));
    CHECK(folder.decision("Kids", "from_age", "34"));
    for (const std::string item : {"kids_daycare", "kids_school", "kids_tuition", "kids_college"}) {
        CHECK(folder.decision("Kids", item, "0"));
    }
    const auto cost_at_38 = [&] { return folder.read().steps.back().years[8].costs_today; };
    const Money wedding_first = cost_at_38();
    CHECK(folder.decision("Kids", "from_age", "31"));
    CHECK(folder.decision("Kids", "for_years", "30"));
    CHECK(std::abs((cost_at_38() - wedding_first).cents) <= 100);
}

TEST_CASE("each action is the same as changing the plan by hand, and more of it moves retiring more") {
    const Folder folder = working_life();
    CHECK(folder.base("growth", "5"));
    CHECK(folder.base("tax_drag", "20"));
    CHECK(folder.base("start", "100000"));
    CHECK(app::delete_decision(folder.path, "Teach"));
    CHECK(app::delete_decision(folder.path, "Big job"));
    const app::Life life = folder.read();
    const auto action = [](const app::Life& from, const std::string& item) {
        for (const app::Action& known : from.actions) {
            if (known.item == item) {
                return known;
            }
        }
        FAIL("no such action: " << item);
        return app::Action{};
    };
    const auto worth_at_65 = [](const app::Life& from) { return from.steps.back().years[35].net_worth_today; };
    const int planned = named(life, "Retire").earliest.value();
    const auto check = [&](const std::string& item) {
        INFO(item);
        const app::Life changed = folder.read();
        const app::Action known = action(life, item);
        CHECK(known.saved == worth_at_65(changed) - worth_at_65(life));
        const int years = planned - named(changed, "Retire").earliest.value();
        CHECK(std::abs(known.months.value() - years * 12) <= 12);
    };
    const auto event = [&](const std::string& item, const std::string& from, const std::string& change, const std::string& value) {
        REQUIRE(app::add_decision(folder.path, "Something else", "Action"));
        CHECK(folder.decision("Action", "from_age", from));
        CHECK(folder.decision("Action", change, value));
        check(item);
        CHECK(app::delete_decision(folder.path, "Action"));
    };
    event("act_spend_less", "30", "add:pay", "6000");
    event("act_wait_years", "35", "add:pay", "6000");
    event("act_spend_more", "30", "add:pay", "-6000");
    event("act_buy", "30", "one_off", "-10000");
    for (const auto& [item, yearly] : {std::pair{"act_less_years", "6000"}, std::pair{"act_more_years", "-6000"}}) {
        REQUIRE(app::add_decision(folder.path, "Something else", "Action"));
        CHECK(folder.decision("Action", "from_age", "30"));
        CHECK(folder.decision("Action", "until_age", "35"));
        CHECK(folder.decision("Action", "add:pay", yearly));
        check(item);
        CHECK(app::delete_decision(folder.path, "Action"));
    }
    CHECK(folder.base("comp", "170000"));
    check("act_raise");
    CHECK(folder.base("comp", "100000"));
    check("act_earn_less");
    check("act_earn_less_always");
    CHECK(folder.base("comp", "150000"));
    CHECK(folder.base("own_401k", "10"));
    check("act_401k");
    CHECK(folder.base("own_401k", ""));

    int last = 0;
    for (const std::string yearly : {"3000", "6000", "12000", "24000", "48000"}) {
        CHECK(folder.base("act_spend_less", yearly));
        const int months = action(folder.read(), "act_spend_less").months.value();
        CHECK(months > last);
        last = months;
    }
    CHECK(folder.base("act_spend_less", "6000"));
    CHECK(action(life, "act_spend_less").months.value() > action(life, "act_wait_years").months.value());
    CHECK(folder.base("act_wait_years", "0"));
    CHECK(action(folder.read(), "act_wait_years").months == action(life, "act_spend_less").months);
}

TEST_CASE("a raise lasts until a lower-paid job, or for as many years as typed") {
    const Folder folder = working_life();
    CHECK(folder.base("growth", "5"));
    CHECK(folder.base("comp", "150000"));
    CHECK(folder.decision("Big job", "comp", "500000"));
    CHECK(folder.decision("Teach", "comp", "80000"));
    const auto action = [&](const std::string& item) {
        for (const app::Action& known : folder.read().actions) {
            if (known.item == item) {
                return known;
            }
        }
        FAIL("no such action: " << item);
        return app::Action{};
    };
    const auto worth = [&] { return folder.read().steps.back().years[35].net_worth_today; };
    const Money planned = worth();

    CHECK(folder.base("act_raise", "30000"));
    CHECK(folder.base("act_raise_for_years", "0"));
    for (const std::string years : {"0", "1", "3", "20", "60"}) {
        INFO("no raise for " << years);
        CHECK(folder.base("act_raise_years", years));
        CHECK(action("act_raise_years").saved == Money{});
        CHECK(action("act_raise_years").months.value_or(0) == 0);
    }
    CHECK(folder.base("act_raise_for_years", "30000"));
    const app::Action every = action("act_raise");
    CHECK(every.until == "Teach");
    Money before;
    for (const std::string years : {"1", "2", "3", "6", "12", "35"}) {
        INFO("a raise for " << years);
        CHECK(folder.base("act_raise_years", years));
        const app::Action some = action("act_raise_years");
        CHECK(some.saved > before);
        before = some.saved;
    }
    const auto start_of = [&](const std::string& name) { return app::start_age(named(folder.read(), name), 30); };
    CHECK(folder.base("act_raise_years", std::to_string(start_of("Teach") - 30)));
    CHECK(action("act_raise_years").saved == every.saved);
    CHECK(folder.base("act_raise_years", std::to_string(start_of("Big job") - 30)));
    const Money first_job_only = action("act_raise_years").saved;

    CHECK(folder.base("comp", "180000"));
    CHECK(worth() - planned == first_job_only);
    CHECK(folder.decision("Big job", "comp", "530000"));
    CHECK(worth() - planned == every.saved);
}

TEST_CASE("money tied up in a home does not hide how far off retiring is") {
    const Folder folder = working_life();
    CHECK(app::delete_decision(folder.path, "Teach"));
    CHECK(app::delete_decision(folder.path, "Big job"));
    CHECK(folder.base("growth", "5"));
    REQUIRE(app::add_decision(folder.path, "Buy a home", "Home"));
    CHECK(folder.decision("Home", "from_age", "36"));
    CHECK(folder.decision("Home", "asset_price", "300000"));
    CHECK(folder.decision("Home", "asset_growth", "8"));
    const auto months = [&](const std::string& yearly) {
        CHECK(folder.base("act_spend_less", yearly));
        for (const app::Action& known : folder.read().actions) {
            if (known.item == "act_spend_less") {
                return known.months.value();
            }
        }
        return -1;
    };
    int last = 0;
    for (const std::string yearly : {"1500", "3000", "4500", "6000", "7500"}) {
        const int now = months(yearly);
        CHECK(now > last);
        last = now;
    }
}

TEST_CASE("earning less in every job lowers later jobs too") {
    const Folder folder = working_life();
    CHECK(folder.decision("Teach", "comp", "80000"));
    const auto saved = [&](const std::string& item) {
        for (const app::Action& action : folder.read().actions) {
            if (action.item == item) {
                return action.saved;
            }
        }
        return Money{};
    };
    const auto worth = [&] { return folder.read().steps.back().years[35].net_worth_today; };
    const Money planned = worth();
    const Money now_only = saved("act_earn_less");
    const Money always = saved("act_earn_less_always");
    CHECK(folder.base("comp", "100000"));
    CHECK(worth() - planned == now_only);
    CHECK(folder.decision("Big job", "comp", "450000"));
    CHECK(folder.decision("Teach", "comp", "30000"));
    CHECK(worth() - planned == always);
    CHECK(always < now_only);
    CHECK(now_only < Money{});
}

TEST_CASE("the rest of the bets and plan B are the same as changing the plan by hand") {
    const Folder folder = working_life();
    CHECK(folder.base("growth", "5"));
    CHECK(folder.base("creep", "1"));
    REQUIRE(app::add_decision(folder.path, "Get married", "Marry"));
    CHECK(folder.decision("Marry", "from_age", "33"));
    CHECK(folder.decision("Marry", "partner_comp", "100000"));
    CHECK(folder.decision("Marry", "partner_until", "55"));
    REQUIRE(app::add_decision(folder.path, "Have kids", "Kids"));
    CHECK(folder.decision("Kids", "from_age", "34"));
    REQUIRE(app::add_decision(folder.path, "Buy a home", "Home"));
    CHECK(folder.decision("Home", "from_age", "36"));
    CHECK(folder.decision("Home", "asset_price", "400000"));
    CHECK(folder.decision("Home", "asset_help", "10000"));
    CHECK(folder.decision("Kids", "kids_college", "40000"));
    const app::Life life = folder.read();
    const auto fixed = [&](const std::string& item) {
        for (const app::Fix& fix : life.risks.fixes) {
            if (fix.item == item) {
                return fix.with;
            }
        }
        FAIL("no such fix: " << item);
        return app::Outcome{};
    };
    const auto check = [&](const std::string& name, const std::string& item, const std::string& changed, const std::string& back, const app::Outcome& expected) {
        INFO(item);
        CHECK(folder.decision(name, item, changed));
        is_same(folder.read(), expected);
        CHECK(folder.decision(name, item, back));
    };
    check("Retire", "from_age", std::to_string(app::find_value(life.base, "plan_b_retire_age")->value), std::to_string(*named(life, "Retire").from_age), fixed("plan_b_retire"));
    check("Marry", "partner_until", "34", "55", setback(life, "partner_stops").alone);
    check("Marry", "partner_until", "60", "55", fixed("plan_b_partner_works"));
    check("Home", "asset_price", "520000", "400000", setback(life, "home_cost").alone);
    check("Home", "asset_price", "300000", "400000", fixed("plan_b_cheaper_home"));
    CHECK(folder.decision("Home", "set:expense:Rent / owning", "16000"));
    const app::Life typed = folder.read();
    CHECK(folder.decision("Home", "set:expense:Rent / owning", "20800"));
    check("Home", "asset_price", "520000", "400000", setback(typed, "home_cost").alone);
    CHECK(folder.decision("Home", "set:expense:Rent / owning", ""));
    check("Home", "asset_help", "110000", "10000", setback(life, "home_help").alone);
    check("Home", "from_age", "39", "36", fixed("plan_b_wait_home"));
    check("Home", "from_age", "34", "36", fixed("plan_b_early_home"));
    check("Kids", "kids_college", "20000", "40000", setback(life, "college_less").alone);
    check("Big job", "from_age", "30", "32", setback(life, "job_early").alone);
    CHECK(folder.base("creep", "2"));
    is_same(folder.read(), setback(life, "creep").alone);
    CHECK(folder.base("creep", "0"));
    is_same(folder.read(), setback(life, "creep_less").alone);
    CHECK(folder.base("creep", "1"));

    const auto happens = [&](const std::string& from, const std::vector<std::pair<std::string, std::string>>& changes, const app::Outcome& expected) {
        INFO(changes.front().first);
        REQUIRE(app::add_decision(folder.path, "Something else", "Event"));
        CHECK(folder.decision("Event", "from_age", from));
        for (const auto& [item, value] : changes) {
            CHECK(folder.decision("Event", item, value));
        }
        is_same(folder.read(), expected);
        CHECK(app::delete_decision(folder.path, "Event"));
    };
    happens("55", {{"one_off", "-200000"}}, setback(life, "parent").alone);
    happens("85", {{"add:expense:Care", "130000"}, {"for_years", "3"}}, setback(life, "old_care").alone);
    happens("30", {{"set:growth", "0"}, {"for_years", "10"}}, setback(life, "flat").alone);
    happens("30", {{"add:pay", "30000"}, {"until_age", "65"}}, setback(life, "side").alone);
    CHECK(folder.decision("Marry", "until_age", "43"));
    happens("43", {{"market_drop", "50"}}, setback(life, "divorce").alone);
}

TEST_CASE("parts of plan B build on each other and on the bets") {
    const Folder folder = working_life();
    REQUIRE(app::add_decision(folder.path, "Buy a home", "Home"));
    CHECK(folder.decision("Home", "from_age", "36"));
    CHECK(folder.decision("Home", "asset_price", "400000"));
    CHECK(folder.decision("Home", "set:expense:Rent / owning", "12000"));
    CHECK(folder.base("bad_home_cost", "50"));
    CHECK(folder.base("wrong_home_cost", "1"));
    CHECK(folder.base("plan_b_home_price", "800000"));
    CHECK(folder.base("plan_b_home_wait", "4"));
    CHECK(folder.base("plan_b_cheaper_home", "1"));
    const auto fix = [](const app::Life& life, const std::string& item) {
        const auto found = std::find_if(life.risks.fixes.begin(), life.risks.fixes.end(), [&](const app::Fix& known) { return known.item == item; });
        REQUIRE(found != life.risks.fixes.end());
        return *found;
    };
    const app::Life priced = folder.read();
    CHECK(fix(priced, "plan_b_cheaper_home").without.earliest == priced.risks.together.earliest);
    CHECK(fix(priced, "plan_b_cheaper_home").with.earliest == priced.risks.with_plan_b.earliest);
    CHECK(folder.base("plan_b_wait_home", "1"));
    const app::Life both = folder.read();
    CHECK(fix(both, "plan_b_wait_home").with.earliest == both.risks.with_plan_b.earliest);
    CHECK(fix(both, "plan_b_wait_home").without.earliest == priced.risks.with_plan_b.earliest);
    CHECK(fix(both, "plan_b_early_home").without.earliest == both.risks.with_plan_b.earliest);

    CHECK(folder.base("plan_b_cheaper_home", "0"));
    CHECK(folder.base("wrong_home_cost", "0"));
    CHECK(folder.base("plan_b_wait_home", "0"));
    CHECK(folder.decision("Home", "asset_price", "800000"));
    CHECK(folder.decision("Home", "set:expense:Rent / owning", "24000"));
    is_same(folder.read(), priced.risks.with_plan_b);
}

TEST_CASE("a tick that cannot matter says which other one is the reason") {
    const Folder folder = working_life();
    REQUIRE(app::add_decision(folder.path, "Get married", "Marry"));
    CHECK(folder.decision("Marry", "from_age", "33"));
    CHECK(folder.decision("Marry", "partner_comp", "90000"));
    REQUIRE(app::add_decision(folder.path, "Buy a home", "Home"));
    CHECK(folder.decision("Home", "from_age", "36"));
    const auto standing = [&](const std::string& item) {
        const app::Life life = folder.read();
        for (const app::Setback& known : life.risks.setbacks) {
            if ((known.is_good ? "right_" : "wrong_") + known.bet == item) {
                return known.standing;
            }
        }
        for (const app::Fix& known : life.risks.fixes) {
            if (known.item == item) {
                return known.standing;
            }
        }
        FAIL("no such tick: " << item);
        return app::Standing{};
    };
    const auto is_blocked = [&](const std::string& item, const std::string& by) {
        INFO(item << " by " << by);
        CHECK_FALSE(standing(item).is_moot);
        CHECK(folder.base(by, "1"));
        CHECK(standing(item).is_moot);
        CHECK(standing(item).blocked_by == by);
        CHECK_FALSE(standing(by).is_moot);
        CHECK(folder.base(item, "1"));
        CHECK(standing(item).is_moot);
        CHECK_FALSE(standing(by).is_moot);
        CHECK(folder.base(item, "0"));
        CHECK(folder.base(by, "0"));
    };
    is_blocked("wrong_job_late", "wrong_job_never");
    is_blocked("right_job_more", "wrong_job_never");
    is_blocked("wrong_divorce", "wrong_marry_never");
    is_blocked("plan_b_partner_works", "wrong_marry_never");
    is_blocked("wrong_home_cost", "plan_b_skip_home");
    is_blocked("right_home_help", "plan_b_skip_home");
    is_blocked("plan_b_cheaper_home", "plan_b_skip_home");
    is_blocked("plan_b_early_home", "plan_b_skip_home");
    CHECK(standing("plan_b_early_home").opposite == "plan_b_wait_home");

    CHECK(standing("wrong_inflation").opposite == "right_inflation_less");
    CHECK(folder.base("right_inflation_less", "1"));
    CHECK_FALSE(standing("wrong_inflation").is_moot);
    CHECK(folder.base("right_inflation_less", "0"));
    CHECK(folder.base("bad_growth", "0"));
    CHECK(standing("wrong_growth").is_moot);
    CHECK(standing("wrong_growth").blocked_by.empty());
}

TEST_CASE("help beyond the price of a home is not counted") {
    const Folder folder = working_life();
    REQUIRE(app::add_decision(folder.path, "Buy a home", "Home"));
    CHECK(folder.decision("Home", "from_age", "36"));
    CHECK(folder.decision("Home", "asset_price", "300000"));
    CHECK(folder.decision("Home", "asset_growth", "0"));
    const auto worth = [&](const std::string& help) {
        CHECK(folder.decision("Home", "asset_help", help));
        const app::Life life = folder.read();
        CHECK_FALSE(life.mistake);
        return life.steps.back().years[6].net_worth;
    };
    const Money covered = worth("300000");
    CHECK(worth("50000") < covered);
    CHECK(worth("500000") == covered);
}

TEST_CASE("the room to spend is the most that still lets work stop as planned") {
    const Folder folder = working_life();
    for (const std::string& ticked : {std::string{"right_windfall"}, std::string{"wrong_job_never"}}) {
        CHECK(folder.base(ticked, "1"));
        const int room = folder.read().risks.room.value();
        const std::string item = room < 0 ? "plan_b_spend_less" : "plan_b_spend_more";
        const std::string amount = room < 0 ? "plan_b_spending" : "plan_b_spending_more";
        const int worse = room < 0 ? -1 : 1;
        CHECK(folder.base(item, "1"));
        CHECK(folder.base(amount, std::to_string(std::abs(room))));
        CHECK(folder.read().risks.with_plan_b.earliest.value() <= 65);
        CHECK(folder.base(amount, std::to_string(std::abs(room) + worse)));
        CHECK(folder.read().risks.with_plan_b.earliest.value_or(200) > 65);
        CHECK(folder.base(ticked, "0"));
        CHECK(folder.base(item, "0"));
    }
}

TEST_CASE("ticked bets go wrong together") {
    const Folder folder = working_life();
    const app::Life plan = folder.read();
    CHECK(folder.base("wrong_job_late", "1"));
    CHECK(folder.base("wrong_job_short", "1"));
    CHECK(folder.base("wrong_job_lost", "1"));
    CHECK(folder.base("wrong_growth", "1"));
    const app::Life ticked = folder.read();
    is_same(ticked, app::Outcome{plan.steps.back().runs_out, named(plan, "Retire").earliest});
    CHECK(folder.base("wrong_job_never", "1"));
    const app::Life never = folder.read();

    add_half_pay(folder);
    CHECK(folder.base("growth", "-2"));
    CHECK(folder.decision("Big job", "from_age", "35"));
    CHECK(folder.decision("Teach", "from_age", "38"));
    is_same(folder.read(), ticked.risks.together);
    CHECK(folder.decision("Teach", "from_age", "40"));
    CHECK(folder.decision("Big job", "on", "0"));
    is_same(folder.read(), never.risks.together);
}

TEST_CASE("AI taking the job for good leaves one lower-paid job until retiring") {
    const Folder folder = working_life();
    CHECK(folder.base("bad_ai_age", "36"));
    CHECK(folder.base("bad_ai_pay", "70000"));
    CHECK(folder.base("wrong_job_late", "1"));
    CHECK(folder.base("wrong_job_replaced", "1"));
    const app::Life life = folder.read();
    CHECK(folder.base("bad_job_late", "5"));
    const app::Life never = folder.read();
    CHECK(folder.base("bad_ai_age", "70"));
    const app::Life after_retiring = folder.read();
    is_same(after_retiring, setback(after_retiring, "job_replaced").alone);

    CHECK(folder.decision("Teach", "on", "0"));
    REQUIRE(app::add_decision(folder.path, "Change jobs", "Left with"));
    CHECK(folder.decision("Left with", "from_age", "36"));
    CHECK(folder.decision("Left with", "comp", "70000"));
    is_same(folder.read(), setback(life, "job_replaced").alone);
    CHECK(folder.decision("Big job", "from_age", "35"));
    is_same(folder.read(), life.risks.together);
    CHECK(folder.decision("Big job", "on", "0"));
    is_same(folder.read(), never.risks.together);
}

TEST_CASE("the plan as ticked is worked out in full and leaves the plan alone") {
    const Folder folder = working_life();
    const app::Life plan = folder.read();
    CHECK(plan.risks.as_ticked == nullptr);
    CHECK(folder.base("wrong_job_never", "1"));
    CHECK(folder.base("plan_b_spend_less", "1"));
    const app::Life ticked = folder.read();
    REQUIRE(ticked.risks.as_ticked != nullptr);
    const app::Life& changed = *ticked.risks.as_ticked;
    CHECK(changed.steps.back().runs_out == ticked.risks.with_plan_b.runs_out);
    CHECK_FALSE(changed.mistake);
    CHECK(ticked.steps.back().years.back().net_worth == plan.steps.back().years.back().net_worth);
    CHECK_FALSE(changed.steps.back().years.back().net_worth == plan.steps.back().years.back().net_worth);
}

TEST_CASE("AI taking the job later than you could retire makes no difference") {
    const Folder folder = working_life();
    CHECK(folder.decision("Teach", "on", "0"));
    const app::Life life = folder.read();
    const int earliest = named(life, "Retire").earliest.value();
    REQUIRE(earliest < 60);
    CHECK(folder.base("bad_ai_age", "60"));
    CHECK(setback(folder.read(), "job_replaced").alone.earliest == earliest);
}

TEST_CASE("each part of plan B counts only when it is ticked") {
    const Folder folder = working_life();
    REQUIRE(app::add_decision(folder.path, "Something else", "Home"));
    CHECK(folder.decision("Home", "from_age", "33"));
    CHECK(folder.decision("Home", "asset_price", "3000000"));
    CHECK(folder.base("wrong_job_never", "1"));
    const app::Risks alone = folder.read().risks;
    CHECK(alone.with_plan_b.runs_out == alone.together.runs_out);
    CHECK(folder.base("plan_b_skip_home", "1"));
    const app::Outcome skipped = folder.read().risks.with_plan_b;
    CHECK_FALSE(skipped.runs_out == alone.together.runs_out);
    CHECK(folder.base("wrong_job_never", "0"));
    CHECK(folder.base("wrong_job_short", "1"));
    const app::Risks bought = folder.read().risks;
    CHECK(bought.with_plan_b.runs_out == bought.together.runs_out);
    CHECK(folder.base("plan_b_skip_home", "0"));
    CHECK(folder.decision("Home", "on", "0"));
    CHECK(folder.decision("Big job", "on", "0"));
    CHECK(folder.decision("Teach", "comp", "40000"));
    CHECK(folder.base("wrong_growth", "1"));
    CHECK(folder.base("plan_b_spend_less", "1"));
    CHECK(folder.base("plan_b_spending", "90"));
    const app::Risks frugal = folder.read().risks;
    CHECK(frugal.with_plan_b.runs_out.value_or(200) > frugal.together.runs_out.value_or(200));
}

TEST_CASE("a most for rent lowers only the rents above it, and only without a home") {
    const Folder folder = working_life();
    CHECK(folder.base("expense:Rent / owning", "20000"));
    CHECK(folder.decision("Teach", "set:expense:Rent / owning", "60000"));
    CHECK(folder.decision("Retire", "set:expense:Rent / owning", "84000"));
    const app::Life usual = folder.read();
    CHECK(app::find_value(usual.base, "plan_b_rent")->value == 2'000'000);
    CHECK(folder.base("plan_b_cap_rent", "1"));
    CHECK(folder.base("plan_b_rent", "30000"));
    const app::Outcome capped = folder.read().risks.with_plan_b;
    CHECK_FALSE(capped.earliest == usual.risks.with_plan_b.earliest);
    CHECK(folder.base("plan_b_cap_rent", "0"));
    CHECK(folder.decision("Teach", "set:expense:Rent / owning", "30000"));
    CHECK(folder.decision("Retire", "set:expense:Rent / owning", "30000"));
    const app::Life by_hand = folder.read();
    CHECK(by_hand.risks.with_plan_b.earliest == capped.earliest);
    CHECK(by_hand.risks.with_plan_b.runs_out == capped.runs_out);

    REQUIRE(app::add_decision(folder.path, "Something else", "Home"));
    CHECK(folder.decision("Home", "from_age", "36"));
    CHECK(folder.decision("Home", "asset_price", "300000"));
    CHECK(folder.base("plan_b_rent", "0"));
    CHECK(folder.base("plan_b_cap_rent", "1"));
    const app::Risks owned = folder.read().risks;
    CHECK(owned.with_plan_b.earliest == owned.together.earliest);
}

TEST_CASE("skipping a home keeps the rent in the plan unless another is typed") {
    const Folder folder = working_life();
    CHECK(folder.base("expense:Rent / owning", "60000"));
    REQUIRE(app::add_decision(folder.path, "Something else", "Home"));
    CHECK(folder.decision("Home", "from_age", "36"));
    CHECK(folder.decision("Home", "asset_price", "300000"));
    CHECK(folder.decision("Home", "set:expense:Rent / owning", "6000"));
    CHECK(folder.decision("Retire", "set:expense:Rent / owning", "84000"));
    CHECK(folder.base("creep", "0"));
    CHECK(folder.base("plan_b_skip_home", "1"));
    const app::Life usual = folder.read();
    CHECK(app::find_value(usual.base, "plan_b_rent")->value == 6'000'000);
    CHECK(usual.risks.fixes.back().with.earliest == usual.risks.with_plan_b.earliest);
    CHECK(folder.base("plan_b_rent", "24000"));
    const app::Life cheap = folder.read();

    CHECK(folder.decision("Home", "on", "0"));
    is_same(folder.read(), usual.risks.with_plan_b);
    CHECK(folder.decision("Home", "on", "1"));
    CHECK(folder.decision("Home", "asset_price", "0"));
    CHECK(folder.decision("Home", "set:expense:Rent / owning", "24000"));
    CHECK(folder.decision("Retire", "set:expense:Rent / owning", "24000"));
    is_same(folder.read(), cheap.risks.with_plan_b);
    CHECK_FALSE(cheap.risks.with_plan_b.earliest == usual.risks.with_plan_b.earliest);
}

TEST_CASE("money to leave behind delays retiring, and a home counts toward it") {
    const Folder folder;
    for (const auto& [item, value] : std::vector<std::pair<std::string, std::string>>{
             {"current_age", "75"}, {"end_age", "80"}, {"growth", "0"}, {"raise", "0"}, {"start", "0"}, {"pay", "30000"},
             {"expense:Living", "10000"}}) {
        CHECK(folder.base(item, value));
    }
    CHECK(folder.read().left_behind == Money{40'000'000});
    add_retirement(folder, "Retire");
    CHECK(folder.decision("Retire", "from_age", "82"));
    CHECK(app::set_life(folder.path, "default", "Retire", "health_until_65", ""));
    CHECK(app::set_life(folder.path, "default", "Retire", "spending", ""));
    CHECK(folder.read().decisions[0].earliest == 82);
    CHECK(folder.read().left_behind == Money{1'000'000});
    CHECK(folder.decision("Retire", "leave", "100000"));
    CHECK(folder.read().decisions[0].earliest == 85);
    CHECK(folder.read().left_behind == Money{1'000'000});
    CHECK(folder.decision("Retire", "from_age", "81"));
    CHECK_FALSE(folder.read().left_behind);
    CHECK(folder.decision("Retire", "leave", "500000"));
    CHECK_FALSE(folder.read().decisions[0].earliest);
    CHECK(folder.decision("Retire", "leave", "100000"));
    REQUIRE(app::add_decision(folder.path, "Give my kids money", "Gift"));
    CHECK(folder.decision("Gift", "from_age", "90"));
    CHECK(folder.decision("Gift", "one_off", "-30000"));
    CHECK(folder.read().decisions[0].earliest == 86);
    CHECK(folder.decision("Gift", "on", "0"));
    REQUIRE(app::add_decision(folder.path, "Something else", "Home"));
    CHECK(folder.decision("Home", "from_age", "90"));
    CHECK(folder.decision("Home", "asset_price", "50000"));
    CHECK(folder.read().decisions[0].earliest == 85);
    CHECK(folder.decision("Retire", "from_age", "85"));
    CHECK(folder.read().left_in_home == Money{5'000'000});
    CHECK(folder.read().left_behind == Money{10'000'000});
}

TEST_CASE("the earliest age leaving nothing is what it would be with nothing to leave") {
    const Folder folder = working_life();
    CHECK_FALSE(named(folder.read(), "Retire").earliest_leaving_nothing);
    const std::optional<int> free = named(folder.read(), "Retire").earliest;
    CHECK(folder.decision("Retire", "leave", "2000000"));
    const app::Life life = folder.read();
    CHECK(named(life, "Retire").earliest_leaving_nothing == free);
    CHECK(named(life, "Retire").earliest != free);
}

TEST_CASE("a market fall is taken once, and retiring waits for what it takes") {
    const Folder folder;
    for (const auto& [item, value] : std::vector<std::pair<std::string, std::string>>{
             {"current_age", "75"}, {"end_age", "95"}, {"growth", "0"}, {"raise", "0"}, {"start", "0"}, {"pay", "30000"},
             {"expense:Living", "10000"}, {"crash", "50"}}) {
        CHECK(folder.base(item, value));
    }
    add_retirement(folder, "Retire");
    CHECK(app::set_life(folder.path, "default", "Retire", "health_until_65", ""));
    CHECK(app::set_life(folder.path, "default", "Retire", "spending", ""));
    CHECK(folder.read().decisions[0].earliest == 82);
    CHECK(setback(folder.read(), "crash").alone.earliest == 85);
    REQUIRE(app::add_decision(folder.path, "Market crash", "Crash"));
    CHECK(folder.decision("Crash", "from_age", "80"));
    CHECK(folder.decision("Retire", "on", "0"));
    const std::vector<app::LifeYear> years = folder.read().steps[1].years;
    CHECK(years[4].net_worth == Money{8'000'000});
    CHECK(years[5].net_worth == Money{7'000'000});
    CHECK(years[6].net_worth == Money{9'000'000});
}

TEST_CASE("growth and the crash follow the mix of stocks unless they are typed") {
    Folder folder;
    folder.stocks = 0.6;
    CHECK(folder.base("current_age", "30"));
    CHECK(folder.base("raise", "0"));
    CHECK(folder.base("tax_drag", "0"));
    app::Life life = folder.read();
    CHECK(life.mix_growth == 610);
    CHECK(life.mix_crash == 2'200);
    CHECK(life.steps[0].years[1].net_worth == Money{10'610'000});
    CHECK(folder.base("growth", "8"));
    CHECK(folder.read().steps[0].years[1].net_worth == Money{10'800'000});
}

TEST_CASE("clearing what was typed brings the default back") {
    Folder folder;
    folder.contributed = Money{1'200'000};
    CHECK(folder.base("current_age", "30"));
    const auto base = [&](const std::string& item) {
        for (const app::LifeValue& entry : folder.read().base) {
            if (entry.item == item) {
                return entry;
            }
        }
        return app::LifeValue{};
    };
    CHECK(base("raise").value == 300);
    CHECK_FALSE(base("raise").is_typed);
    CHECK(base("retirement").value == 1'200'000);
    CHECK(app::set_life(folder.path, "default", "", "expense:Rent / owning", "20000"));
    CHECK(folder.base("expense:Rent / owning", "25000"));
    CHECK(base("expense:Rent / owning").value == 2'500'000);
    CHECK(base("expense:Rent / owning").fallback == 2'000'000);
    CHECK(folder.base("expense:Rent / owning", ""));
    CHECK(base("expense:Rent / owning").value == 2'000'000);
    CHECK(folder.base("expense:Fun", "100"));
    CHECK(folder.base("expense:Fun", ""));
    CHECK(base("expense:Fun").item == "expense:Fun");
    CHECK(app::set_life(folder.path, "default", "", "expense:Fun", ""));
    CHECK(base("expense:Fun").item.empty());

    add_retirement(folder, "Retire");
    CHECK(folder.read().decisions[0].from_age == 60);
    CHECK(folder.decision("Retire", "from_age", "50"));
    CHECK(folder.decision("Retire", "from_age", ""));
    CHECK(folder.read().decisions[0].from_age == 60);
    CHECK(folder.decision("Retire", "set:pay", "1000"));
    CHECK(folder.decision("Retire", "set:pay", ""));
    CHECK(folder.read().decisions[0].effects[0].value == 0);
    REQUIRE(app::add_decision(folder.path, "Something else", "Move"));
    CHECK(folder.decision("Move", "set:expense:Rent / owning", ""));
    CHECK(folder.read().decisions[1].effects[0].value == 2'000'000);
    CHECK(folder.base("expense:Rent / owning", "30000"));
    CHECK(folder.read().decisions[1].effects[0].value == 3'000'000);
}

TEST_CASE("spending less leaves alone the costs the same decision sets") {
    const Folder folder;
    for (const auto& [item, value] : std::vector<std::pair<std::string, std::string>>{
             {"current_age", "70"}, {"raise", "0"}, {"expense:Rent", "10000"}, {"expense:Travel", "2000"}}) {
        CHECK(folder.base(item, value));
    }
    REQUIRE(app::add_decision(folder.path, "Something else", "Slow down"));
    CHECK(folder.decision("Slow down", "spending", "80"));
    CHECK(folder.read().steps[1].years[0].invested == Money{-960'000});
    CHECK(folder.decision("Slow down", "set:expense:Travel", "5000"));
    CHECK(folder.read().steps[1].years[0].invested == Money{-1'300'000});
}

TEST_CASE("each kind of decision has its own defaults, and they follow what is set") {
    const Folder folder;
    CHECK(folder.base("current_age", "30"));
    CHECK(app::set_life(folder.path, "default", "", "expense:Rent / owning", "24000"));
    CHECK(app::set_life(folder.path, "default", "", "expense:Groceries", "30000"));
    CHECK(app::set_life(folder.path, "default", "", "expense:Gym", "1200"));
    const auto value = [&](std::size_t index, const std::string& item) {
        for (const app::LifeValue& change : folder.read().decisions[index].effects) {
            if (change.item == item) {
                return change.value;
            }
        }
        return std::int64_t{-1};
    };
    REQUIRE(app::add_decision(folder.path, "Have kids", "Family"));
    CHECK(value(0, "set:expense:Rent / owning") == 8'040'000);
    CHECK(value(0, "set:expense:Groceries") == 3'000'000);
    CHECK(value(0, "set:expense:Everything else") == 960'000);
    CHECK(folder.base("expense:Everything else", "12000"));
    CHECK(value(0, "set:expense:Everything else") == 2'160'000);
    CHECK(value(0, "kids_college") == 3'100'000);
    CHECK(folder.read().decisions[0].for_years == 24);
    CHECK(folder.decision("Family", "set:expense:Rent / owning", "1"));
    CHECK(folder.decision("Family", "set:expense:Rent / owning", ""));
    CHECK(value(0, "set:expense:Rent / owning") == 8'040'000);
    CHECK(folder.decision("Family", "set:expense:Gym", ""));
    CHECK(value(0, "set:expense:Gym") == 120'000);
    REQUIRE(app::add_decision(folder.path, "Buy a home", "Condo"));
    CHECK(value(1, "asset_price") == 120'000'000);
    CHECK(value(1, "set:expense:Rent / owning") == 2'400'000);
    CHECK(folder.decision("Condo", "asset_price", "1000000"));
    CHECK(value(1, "set:expense:Rent / owning") == 2'000'000);
    REQUIRE(app::add_decision(folder.path, "Something else", "Become a teacher"));
    CHECK(folder.decision("Become a teacher", "set:pay", ""));
    REQUIRE(app::rename_decision(folder.path, "Family", "Kids"));
    CHECK(value(0, "set:expense:Rent / owning") == 8'040'000);
    CHECK_FALSE(folder.read().decisions[0].about.empty());
}

TEST_CASE("a decision can last until another one starts, and follows it") {
    const Folder folder;
    for (const auto& [item, value] : std::vector<std::pair<std::string, std::string>>{
             {"current_age", "75"}, {"end_age", "95"}, {"growth", "0"}, {"raise", "0"}, {"start", "0"}, {"pay", "20000"},
             {"expense:Living", "10000"}}) {
        CHECK(folder.base(item, value));
    }
    REQUIRE(app::add_decision(folder.path, "Something else", "Partner"));
    REQUIRE(app::add_decision(folder.path, "Something else", "Retire"));
    CHECK(folder.decision("Partner", "add:pay", "10000"));
    CHECK(folder.decision("Partner", "for_years", "5"));
    CHECK(folder.read().decisions[0].until_age == 80);
    CHECK(folder.decision("Partner", "from_age", "77"));
    CHECK(folder.read().decisions[0].until_age == 82);
    CHECK_FALSE(folder.decision("Partner", "for_years", "0"));
    CHECK(folder.decision("Partner", "from_age", ""));
    CHECK(folder.decision("Partner", "until_age", "80"));
    CHECK_FALSE(folder.read().decisions[0].for_years);
    CHECK(folder.decision("Partner", "for_years", "5"));
    CHECK(folder.decision("Partner", "until_decision", "Retire"));
    CHECK_FALSE(folder.read().decisions[0].until_age);
    CHECK(folder.decision("Retire", "from_age", "90"));
    CHECK(folder.decision("Retire", "set:pay", "0"));
    CHECK(folder.read().steps[1].years[15].invested == Money{2'000'000});
    CHECK(folder.read().steps[2].years[14].invested == Money{2'000'000});
    CHECK(folder.read().steps[2].years[15].invested == Money{-1'000'000});
    CHECK(folder.read().decisions[1].earliest == 82);
    CHECK(folder.decision("Partner", "until_decision", ""));
    CHECK(folder.read().decisions[1].earliest == 75);
    CHECK(folder.decision("Partner", "until_decision", "Retire"));
    CHECK(folder.decision("Retire", "from_age", "85"));
    CHECK(folder.read().steps[2].years[10].invested == Money{-1'000'000});
    REQUIRE(app::rename_decision(folder.path, "Retire", "Stop"));
    CHECK(folder.read().decisions[0].until_decision == "Stop");
    CHECK_FALSE(folder.decision("Partner", "until_decision", "Partner"));
    CHECK_FALSE(folder.decision("Partner", "until_decision", "Missing"));
    CHECK(folder.decision("Stop", "on", "0"));
    CHECK(folder.read().steps[1].years[20].invested == Money{2'000'000});
    REQUIRE(app::delete_decision(folder.path, "Stop"));
    CHECK(folder.read().decisions[0].until_decision.empty());
    CHECK(folder.decision("Partner", "until_age", "80"));
    CHECK(folder.read().steps[1].years[5].invested == Money{1'000'000});
}

TEST_CASE("total pay sets take-home pay and the 401(k), and is worked back when it is not given") {
    const Folder folder;
    CHECK(folder.base("current_age", "30"));
    const std::int64_t taken_home = app::paycheck(Money{24'000'000}, {}).take_home.cents / 100;
    CHECK(app::set_life(folder.path, "default", "", "pay", std::to_string(taken_home)));
    CHECK(folder.read().pay.check.total == Money{24'000'000});
    CHECK_FALSE(folder.read().pay.is_given);
    CHECK(folder.base("comp", "200000"));
    const app::PayRules rules;
    const app::Paycheck now = app::paycheck(Money{20'000'000}, rules);
    CHECK(folder.read().pay.is_given);
    CHECK(folder.read().steps[0].years[0].invested == now.take_home + now.own_401k + now.match);
    CHECK(folder.base("pay", "100000"));
    CHECK(folder.read().steps[0].years[0].invested == Money{10'000'000} + now.own_401k + now.match);
    CHECK(folder.base("pay", ""));

    REQUIRE(app::add_decision(folder.path, "Change jobs", "Job"));
    CHECK(folder.read().decisions[0].pay->check.total == Money{20'000'000});
    CHECK(folder.read().steps[1].years[0].invested == folder.read().steps[0].years[0].invested);
    CHECK(folder.decision("Job", "comp", "500000"));
    const app::Paycheck job = app::paycheck(Money{50'000'000}, rules);
    CHECK(folder.read().steps[1].years[0].invested == job.take_home + job.own_401k + job.match);
    CHECK(folder.decision("Job", "comp", ""));
    CHECK(folder.read().steps[1].years[0].invested == folder.read().steps[0].years[0].invested);

    REQUIRE(app::add_decision(folder.path, "Become a teacher", "Teach"));
    CHECK(folder.read().steps[2].years[0].invested == app::paycheck(Money{8'016'600}, rules).take_home);
    add_retirement(folder, "Retire");
    CHECK_FALSE(folder.read().decisions[2].pay);
}

TEST_CASE("a teacher's pay follows the schedule and years taught earn a pension") {
    const Folder folder = working_life();
    CHECK(folder.decision("Teach", "pay_steps", "1"));
    CHECK(folder.decision("Teach", "pension", ""));
    CHECK(folder.decision("Teach", "comp", "80166"));
    CHECK(folder.decision("Retire", "from_age", "62"));
    app::Life life = folder.read();
    CHECK_FALSE(life.mistake);
    const auto year = [&](int age) -> const app::LifeYear& { return life.steps.back().years[static_cast<std::size_t>(age - 30)]; };
    CHECK(year(40).pay_today == app::paycheck(Money{8'016'600}, {.is_married = false, .own_rate = 0.06, .match_rate = 0.0}).take_home);
    CHECK(year(61).pay_today == app::paycheck(Money{13'410'600}, {.is_married = false, .own_rate = 0.06, .match_rate = 0.0}).take_home);
    const double final_pay = (121'176.0 + 134'106.0 + 134'106.0) / 3.0;
    CHECK(named(life, "Teach").pension_from == 63);
    CHECK(std::abs(app::effect(named(life, "Teach"), "pension") / 100.0 - final_pay * 0.39) < 0.02);
    CHECK(year(62).pay_today == Money{});
    const Money kept = year(63).pay_today;
    CHECK(std::abs(kept.cents / 100.0 - (final_pay * 0.39 - (50'400 - 12'400) * 0.12 - 1'240)) < 3'000.0);
    CHECK(year(68).pay_today > kept);

    CHECK(folder.decision("Retire", "from_age", "44"));
    life = folder.read();
    CHECK_FALSE(life.mistake);
    CHECK(app::effect(named(life, "Teach"), "pension") == 0);

    CHECK(folder.decision("Retire", "from_age", "50"));
    CHECK(folder.base("raise", "3"));
    CHECK(folder.base("growth", "5"));
    life = folder.read();
    CHECK_FALSE(life.mistake);
    const double left_at_50 = (102'262.5 * std::pow(1.03, 17 - 16) + 104'967 * std::pow(1.03, 18 - 16) + 104'967 * std::pow(1.03, 19 - 16)) / 3.0;
    CHECK(std::abs(app::effect(named(life, "Teach"), "pension") / 100.0 - left_at_50 / 6.0 * std::pow(1.03, 16 - 33)) < 0.02);
    CHECK(year(75).pay_today < year(63).pay_today);
    CHECK(folder.base("act_raise_for_years", "0"));
    CHECK(folder.base("act_raise_years", "13"));
    life = folder.read();
    for (const app::Action& action : life.actions) {
        if (action.item == "act_raise_years") {
            CHECK(action.saved == Money{});
            CHECK(action.months == 0);
        }
    }
}

TEST_CASE("selling a home pays off the mortgage, costs and tax, and rent starts again") {
    const Folder folder = working_life();
    CHECK(folder.base("expense:Rent / owning", "24000"));
    REQUIRE(app::add_decision(folder.path, "Buy a home", "Home"));
    CHECK(folder.decision("Home", "from_age", "36"));
    CHECK(folder.decision("Home", "asset_price", "1000000"));
    CHECK(folder.decision("Home", "asset_growth", "5"));
    CHECK(folder.decision("Home", "set:expense:Rent / owning", "20000"));
    CHECK(folder.decision("Home", "asset_sold", "50"));
    const app::Life life = folder.read();
    CHECK_FALSE(life.mistake);
    const std::vector<app::LifeYear>& years = life.steps.back().years;
    CHECK(years[19].assets > Money{});
    CHECK(years[20].assets == Money{});
    CHECK(years[20].housing_today == Money{2'400'000});
    CHECK(years[19].housing_today > Money{2'000'000});
    const double bought = 1'000'000 * std::pow(1.05, 6);
    const double received = 1'000'000 * std::pow(1.05, 20) * 0.92;
    const double rate = 0.072 / 12;
    const double grown = std::pow(1 + rate, 14 * 12);
    const double payment = bought * 0.8 * rate / (1 - std::pow(1 + rate, -360));
    const double owed = bought * 0.8 * grown - payment * (grown - 1) / rate;
    const double left = received - owed - (received - bought - 250'000) * 0.30;
    const double gained = (years[20].net_worth - years[19].net_worth - years[19].invested).cents / 100.0;
    CHECK(std::abs(gained - left) < 2.0);
    CHECK(folder.decision("Home", "asset_sold", "36"));
    CHECK(folder.read().steps.back().years.back().assets > Money{});
}

TEST_CASE("replayed markets average what the plan expects and only change their order") {
    for (const double planned : {0.04, 0.05, 0.075}) {
        const std::vector<double> ups = app::market_ups_and_downs(planned);
        double logs = 0.0;
        for (const double up : ups) {
            logs += std::log(up);
        }
        CHECK(ups.size() == 98);
        CHECK(std::abs(logs) < 1e-9);
    }
    const std::vector<double> stocks = app::market_ups_and_downs(0.08);
    CHECK(std::abs(stocks[2008 - 1928] / stocks[2009 - 1928] - (1 - 0.3655) / (1 + 0.0009) / ((1 + 0.2594) / (1 + 0.0272))) < 0.001);
}

TEST_CASE("the safe age survives nearly every start and is never before the plain one") {
    const Folder folder = working_life();
    CHECK(folder.base("raise", "3"));
    CHECK(folder.base("growth", "6"));
    CHECK(folder.decision("Teach", "on", "0"));
    CHECK(folder.decision("Retire", "leave", "0"));
    CHECK(folder.decision("Retire", "set:growth", "6"));
    const auto failures = [](const app::Replay& replay) {
        return std::count_if(replay.starts.begin(), replay.starts.end(), [](const app::ReplayStart& start) { return start.runs_out.has_value(); });
    };
    app::Life life = folder.read();
    const int plain = named(life, "Retire").earliest.value();
    const int safe = life.replay.value().safe_age.value();
    CHECK(life.replay->starts.size() == 98);
    CHECK(safe >= plain);
    CHECK(folder.decision("Retire", "from_age", std::to_string(safe)));
    CHECK(failures(folder.read().replay.value()) <= 9);
    CHECK(folder.decision("Retire", "from_age", std::to_string(safe - 1)));
    life = folder.read();
    CHECK((failures(life.replay.value()) > 9 || safe - 1 < 33));
    CHECK(folder.decision("Retire", "on", "0"));
    CHECK_FALSE(folder.read().replay);
}

TEST_CASE("saved plans are compared with the one being edited and can be put back") {
    const Folder folder = working_life();
    REQUIRE(app::save_plan(folder.path, "Teaching"));
    CHECK(folder.decision("Teach", "on", "0"));
    CHECK(folder.decision("Retire", "from_age", "60"));
    CHECK(folder.base("wrong_growth", "1"));
    CHECK(folder.base("act_raise", "7000"));
    const app::Holdings today{Money{10'000'000}, {}, 1.0, {}};
    const auto plans = app::compare_plans(folder.path, today, std::nullopt);
    REQUIRE(plans);
    REQUIRE(plans->size() == 2);
    const app::PlanSummary& now = plans->front();
    const app::PlanSummary& saved = plans->back();
    CHECK(saved.name == "Teaching");
    CHECK(now.ticked == 1);
    CHECK(saved.stops == 65);
    CHECK(now.outcome.earliest == folder.read().risks.with_plan_b.earliest);
    REQUIRE(saved.changes.size() == 3);
    CHECK(saved.changes[0].item == "wrong_growth");
    CHECK(saved.changes[1].decision == "Retire");
    CHECK(saved.changes[1].now == 60);
    CHECK(saved.changes[1].there == 65);
    CHECK(saved.changes[2].item == "on");

    REQUIRE(app::use_plan(folder.path, "Teaching"));
    CHECK(named(folder.read(), "Teach").is_on);
    REQUIRE(app::use_plan(folder.path, std::string{app::replaced_plan}));
    CHECK_FALSE(named(folder.read(), "Teach").is_on);
    REQUIRE(app::use_plan(folder.path, std::string{app::replaced_plan}));
    CHECK(named(folder.read(), "Teach").is_on);
    CHECK_FALSE(app::use_plan(folder.path, "Nothing"));
    for (const char* name : {"", "../life", ".hidden", "a/b"}) {
        CHECK_FALSE(app::save_plan(folder.path, name));
        CHECK_FALSE(app::delete_plan(folder.path, name));
    }
    CHECK(app::delete_plan(folder.path, "Teaching"));
    CHECK_FALSE(app::delete_plan(folder.path, "Teaching"));
}

TEST_CASE("what the plan expects over part of a year") {
    const app::Tally whole = app::planned_over(Money{10'000'000}, Money{1'200'000}, 0.10, 1.0);
    CHECK(whole.saved == Money{1'200'000});
    CHECK(whole.earned == Money{1'000'000 + 58'571});
    const app::Tally half = app::planned_over(Money{10'000'000}, Money{1'200'000}, 0.0, 0.5);
    CHECK(half.saved == Money{600'000});
    CHECK(half.earned == Money{});
}

TEST_CASE("the goal follows the plan to the end of the year") {
    using namespace std::chrono;
    CHECK(app::goal_date(year{2026} / December / 27) == year{2027} / December / 31);
    CHECK(app::goal_date(year{2027} / September / 30) == year{2027} / December / 31);
    const std::vector<app::Flow> flows = {{.age = 30, .at_once = 999.0, .growth = 0.10, .invested = 1'200'000, .saved = 300'000},
                                          {.age = 31, .at_once = -500'000, .growth = 0.0, .invested = 2'400'000, .saved = 0}};
    const app::Goal half = app::goal(flows, Money{10'000'000}, year{2027} / July / 1);
    const double part = 183 / 365.25;
    CHECK(half.planned.saved == Money{std::llround(1'200'000 * part)});
    CHECK(half.once == Money{});
    const app::Goal longer = app::goal(flows, Money{10'000'000}, year{2026} / October / 1);
    const double rest = 456 / 365.25 - 1;
    CHECK(longer.once == Money{-500'000});
    CHECK(longer.into_retirement == Money{300'000});
    CHECK(std::abs(longer.planned.saved.cents - (1'200'000 + 2'400'000 * rest)) < 2);
    CHECK(longer.planned.earned == Money{1'058'571});
}

TEST_CASE("a replayed start adds up every year and runs out when the bars say it does") {
    const Folder folder = working_life();
    CHECK(folder.base("raise", "3"));
    CHECK(folder.base("growth", "6"));
    CHECK(folder.decision("Teach", "on", "0"));
    CHECK(folder.decision("Retire", "leave", "0"));
    const app::Life life = folder.read();
    const app::Holdings today;
    const std::optional<app::Replay> starts = app::replay(life, today);
    REQUIRE(starts);
    for (const app::ReplayStart& start : starts->starts) {
        const std::vector<app::ReplayYear> years = app::replay_years(life, today, start.year);
        REQUIRE_FALSE(years.empty());
        CHECK(years.front().age == starts->age);
        CHECK(years.front().year == start.year);
        std::optional<int> broke;
        for (std::size_t i = 0; i < years.size(); ++i) {
            CHECK(years[i].opened + years[i].made + years[i].moved == years[i].closed);
            CHECK((i == 0 || std::abs(years[i].opened.cents - years[i - 1].closed.cents) <= 1));
            CHECK(years[i].market.has_value() == (years[i].year <= 2025));
            broke = !broke && years[i].is_broke ? std::optional{years[i].age} : broke;
        }
        CHECK(broke == start.runs_out);
    }
    CHECK(app::replay_years(life, today, 1900).empty());
}
