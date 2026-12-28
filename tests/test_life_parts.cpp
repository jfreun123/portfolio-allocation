#include "app/life/edit.hpp"
#include "app/life/work_out.hpp"
#include "app/life/defaults.hpp"
#include "app/life/file.hpp"
#include "app/life/home.hpp"
#include "app/life/items.hpp"
#include "app/life/kids.hpp"
#include "app/life/retire.hpp"
#include "app/life/stages.hpp"
#include "app/life/standing.hpp"
#include "app/life/walk.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>

#include <filesystem>
#include <string>
#include <vector>

using namespace portfolio;
using namespace portfolio::app;
using Catch::Approx;

namespace {

Decision decision(const std::string& name, int from_age, std::vector<LifeValue> effects) {
    return {.name = name, .kind = name, .is_on = true, .from_age = from_age, .effects = std::move(effects)};
}

Decision kids(int from_age) {
    return decision("Have kids", from_age,
                    {{.item = "kids_daycare", .value = 100}, {.item = "kids_school", .value = 10}, {.item = "kids_college", .value = 1'000}});
}

Path path_of(Amounts base, std::vector<const Decision*> decisions) {
    return {.base = std::move(base), .decisions = std::move(decisions), .current_age = 30};
}

std::vector<std::string> texts(const std::vector<Milestone>& milestones) {
    std::vector<std::string> found;
    for (const Milestone& milestone : milestones) {
        found.push_back(std::to_string(milestone.age) + " " + milestone.text);
    }
    return found;
}

}

TEST_CASE("each item has a unit and a range") {
    CHECK(rule_of("base", "growth")->unit == Unit::Percent);
    CHECK(rule_of("base", "expense:Food")->unit == Unit::Dollars);
    CHECK(rule_of("decision", "set:growth")->high == 30);
    CHECK(rule_of("decision", "partner_until")->unit == Unit::Age);
    CHECK_FALSE(rule_of("base", "one_off"));
    CHECK_FALSE(rule_of("decision", "set:nothing"));
    CHECK_FALSE(rule_of("other", "growth"));
}

TEST_CASE("a value outside its range is refused with a reason") {
    CHECK(check_range(*rule_of("decision", "one_off"), -500));
    CHECK(check_range(*rule_of("decision", "add:expense:Food"), -500));
    CHECK(check_range(*rule_of("decision", "set:expense:Food"), -500).error() == "that can't be below $0");
    CHECK(check_range(*rule_of("base", "raise"), 2'100).error() == "that has to be between -5% and 20%");
    CHECK(check_range(*rule_of("base", "comp"), 100'000'000'001).error() == "that is over $1 billion, so it looks like a typo");
}

TEST_CASE("typed values are read and stored in one form") {
    CHECK(parse_value(Unit::Percent, " 7.5 %").value() == 750);
    CHECK(parse_value(Unit::Age, "65").value() == 65);
    CHECK_FALSE(parse_value(Unit::Age, "65.5"));
    CHECK(stored_value(Unit::Age, 65) == "65");
    CHECK(stored_value(Unit::Switch, 7) == "1");
    CHECK(stored_value(Unit::Dollars, 123'450) == "1234.50");
}

TEST_CASE("a plan is read from its rows alone") {
    const CsvTable table{{"kind", "name", "item", "value"},
                         {{"default", "", "expense:Food", "900"},
                          {"base", "", "expense:Food", "1000"},
                          {"decision", "Move", "", "Pay more rent"},
                          {"default", "Move", "from_age", "31"},
                          {"default", "Move", "set:expense:Food", ""}}};
    const auto plan = read_plan(table);
    REQUIRE(plan);
    REQUIRE(plan->base.size() == 1);
    CHECK(plan->base[0].value == 100'000);
    CHECK(plan->base[0].fallback == 90'000);
    REQUIRE(plan->decisions.size() == 1);
    CHECK(plan->decisions[0].kind == "Pay more rent");
    CHECK(plan->decisions[0].from_age_fallback == 31);
    CHECK_FALSE(plan->decisions[0].effects[0].has_given_fallback);
    CHECK_FALSE(read_plan(CsvTable{table.header, {{"base", "", "nonsense", "1"}}}));
}

TEST_CASE("a path knows who is active and when") {
    Decision first = decision("First job", 32, {{.item = "set:pay", .value = 1}});
    Decision second = decision("Second job", 40, {{.item = "set:pay", .value = 2}});
    first.is_job = second.is_job = true;
    Decision trip = decision("Trip", 20, {});
    trip.until_decision = "First job";
    const Path path = path_of({}, {&trip, &first, &second});
    CHECK(path.start(trip) == 30);
    CHECK(path.end(trip) == 32);
    CHECK(path.end(first) == 40);
    CHECK_FALSE(path.end(second));
    CHECK(path.next_job(first) == &second);
    CHECK(path.active(31) == std::vector<const Decision*>{&trip});
    CHECK(path.active(32) == std::vector<const Decision*>{&first});
    CHECK(path.active(90) == std::vector<const Decision*>{&second});
}

TEST_CASE("a partner earns from their latest job until they stop") {
    const Decision wedding = decision("Get married", 32, {{.item = "partner_comp", .value = 500}, {.item = "partner_until", .value = 60}});
    const Decision raise = decision("Raise", 40, {{.item = "partner_pay", .value = 900}, {.item = "partner_until", .value = 50}});
    const Path path = path_of({}, {&wedding, &raise});
    CHECK(path.marriage(31) == nullptr);
    CHECK(path.marriage(32) == &wedding);
    CHECK(path.partner_total(wedding, 39) == Money{500});
    CHECK(path.partner_total(wedding, 40) == Money{900});
    CHECK(path.partner_total(wedding, 50) == Money{});
}

TEST_CASE("costs follow each kid as they grow up") {
    const Decision family = kids(32);
    const auto total = [&](int since) {
        double sum = 0.0;
        for (const KidCost& cost : kid_costs) {
            sum += kids_cost(family, cost, since);
        }
        return sum;
    };
    CHECK(total(0) == 100);
    CHECK(total(2) == 200);
    CHECK(total(4) == 110);
    CHECK(total(6) == 20);
    CHECK(total(18) == 1'010);
    CHECK(total(20) == 2'000);
    CHECK(total(22) == 1'000);
    CHECK(total(24) == 0);
}

TEST_CASE("any number of kids can come any years apart") {
    const auto family = [](int count, int apart) {
        Decision decision = kids(32);
        decision.effects.push_back({.item = "kids_count", .value = count});
        decision.effects.push_back({.item = "kids_apart", .value = apart});
        return decision;
    };
    const KidCost& daycare = kid_costs[0];
    CHECK(kids_cost(family(1, 2), daycare, 2) == 100);
    CHECK(kids_cost(family(3, 1), daycare, 2) == 300);
    CHECK(kids_cost(family(3, 1), daycare, 4) == 200);
    CHECK(kids_cost(family(2, 0), daycare, 0) == 200);
    CHECK(kids_cost(family(2, 10), daycare, 5) == 0);
    CHECK(kids_years(family(1, 2)) == 22);
    CHECK(kids_years(family(2, 2)) == 24);
    CHECK(kids_years(family(4, 3)) == 31);
    CHECK(texts(kids_milestones(family(1, 2), 32, std::nullopt)) ==
          std::vector<std::string>{"36 Your kid starts school", "50 Your kid starts college", "54 Your kid finishes college"});
    CHECK(texts(kids_milestones(family(2, 0), 32, 40)) == std::vector<std::string>{"36 Every kid starts school"});
    CHECK(texts(kids_milestones(family(3, 1), 32, 34)) == std::vector<std::string>{"33 Second kid is born", "34 Third kid is born"});
}

TEST_CASE("interest counts in full up to the debt limit, and in part over it") {
    const auto after = [](std::int64_t price, int since) {
        return home_after(decision("Home", 32, {{.item = "asset_price", .value = price}, {.item = "asset_down", .value = 2'000}, {.item = "asset_rate", .value = 600}}),
                          0, since, 0.0);
    };
    const auto paid = [&](std::int64_t price, int since) { return after(price, since).repaid - after(price, since).owed + after(price, since + 1).owed; };
    CHECK(std::abs(after(40'000'000, 0).interest - paid(40'000'000, 0)) < 1.0);
    CHECK(after(40'000'000, 0).interest > 0.058 * 32'000'000);
    CHECK(after(40'000'000, 0).interest < 0.060 * 32'000'000);
    CHECK(after(200'000'000, 0).interest < paid(200'000'000, 0) * 0.48);
    CHECK(after(200'000'000, 0).interest > paid(200'000'000, 0) * 0.46);
    CHECK(after(40'000'000, 30).interest == 0.0);
}

TEST_CASE("milestones say which kid it is") {
    CHECK(texts(kids_milestones(kids(32), 32, std::nullopt)) ==
          std::vector<std::string>{"34 Second kid is born", "36 First kid starts school", "38 Second kid starts school", "50 First kid starts college",
                                   "52 Second kid starts college", "54 First kid finishes college", "56 Second kid finishes college"});
    CHECK(texts(kids_milestones(kids(32), 32, 36)) == std::vector<std::string>{"34 Second kid is born", "36 First kid starts school"});
    const Decision no_college = decision("Have kids", 32, {{.item = "kids_school", .value = 10}});
    CHECK(texts(kids_milestones(no_college, 32, std::nullopt)).back() == "52 Second kid finishes school");
    CHECK(kids_milestones(decision("Have kids", 32, {}), 32, std::nullopt).empty());
}

TEST_CASE("a mortgage is paid off on time") {
    const Mortgage mortgage{.borrowed = 100'000.0, .monthly_rate = 0.005};
    CHECK(mortgage.payment() == Approx(599.55).margin(0.01));
    CHECK(mortgage.owed(0) == Approx(100'000.0));
    CHECK(mortgage.owed(mortgage_years) == Approx(0.0).margin(0.01));
    CHECK(Mortgage{.borrowed = 36'000.0}.payment() == Approx(100.0));
}

TEST_CASE("help pays what is due at once before it lowers the mortgage") {
    const auto buy = [](std::int64_t help) {
        return home_after(decision("Home", 32, {{.item = "asset_price", .value = 1'000}, {.item = "asset_down", .value = 2'000}, {.item = "asset_help", .value = help}}),
                          0, 0, 0.0);
    };
    CHECK(buy(0).upfront == Approx(200.0));
    CHECK(buy(0).owed == Approx(800.0));
    CHECK(buy(150).upfront == Approx(50.0));
    CHECK(buy(300).upfront == Approx(0.0));
    CHECK(buy(300).owed == Approx(700.0));
    CHECK(home_after(decision("None", 32, {}), 0, 5, 0.0).worth == 0.0);
}

TEST_CASE("savings below zero draw on retirement and pay the tax") {
    Savings savings{.open = -90.0, .retirement = 1'000.0};
    savings.draw_on_retirement(0.10);
    CHECK(savings.open == Approx(0.0).margin(1e-9));
    CHECK(savings.retirement == Approx(900.0));
    savings.fall_to(0.5);
    CHECK(savings.retirement == Approx(450.0));
    savings.open = -10.0;
    savings.grow(0.10, 0.20);
    CHECK(savings.open == Approx(-10.0));
    CHECK(savings.retirement == Approx(495.0));
}

TEST_CASE("a walk invests what is left each year") {
    const Decision cheaper = decision("Cheaper", 31, {{.item = "set:expense:Food", .value = 100}});
    const Path path = path_of({{"end_age", 32}, {"pay", 1'000}, {"expense:Food", 400}}, {&cheaper});
    const LifeStep step = walk(path, Savings{.open = 5'000.0}, Keep::Budget);
    REQUIRE(step.years.size() == 3);
    CHECK(step.years[0].invested == Money{600});
    CHECK(step.years[1].invested == Money{900});
    CHECK(step.years[2].net_worth == Money{6'500});
    CHECK(step.years[1].budget[0].source == "Cheaper");
    CHECK(walk(path, Savings{.open = 5'000.0}).years[1].budget.empty());

    const std::vector<Stage> stages = split_stages(step.years);
    REQUIRE(stages.size() == 2);
    CHECK(stages[0].last_age == 30);
    CHECK(stages[1].first_age == 31);
    CHECK(stages[1].last_age == 32);
}

TEST_CASE("work can stop once savings cover the rest") {
    Life life{.base = {{.item = "end_age", .value = 95}, {.item = "pay", .value = 200}, {.item = "expense:Food", .value = 100}},
              .current_age = 86,
              .decisions = {decision("Retire / FI", 60, {{.item = "set:pay", .value = 0}})}};
    CHECK(earliest_age(life, 0, Savings{}) == 91);
    CHECK(earliest_age(life, 0, Savings{.open = 1'000.0}) == 86);
    life.decisions[0].effects.push_back({.item = "leave", .value = 200});
    CHECK(earliest_age(life, 0, Savings{}) == 92);
}

TEST_CASE("defaults build on the decision before") {
    Life life;
    life.base = {{.item = "expense:Food", .value = 1'000}};
    fill_base(life, Holdings{});
    life.decisions = {decision("Get married", 32, {{.item = "set:expense:Food", .is_typed = false}}),
                      decision("Retire / FI", 60, {{.item = "set:expense:Food", .is_typed = false}})};
    life.base.push_back({.item = "creep", .value = 0});
    for (LifeValue& value : life.base) {
        value.value = value.item == "creep" ? 0 : value.value;
    }
    fill_decisions(life, 30);
    CHECK(life.decisions[0].effects[0].value == 1'500);
    CHECK(life.decisions[1].effects[0].value == 1'500);
    life.decisions[0].effects[0] = {.item = "set:expense:Food", .value = 4'000};
    fill_decisions(life, 30);
    CHECK(life.decisions[0].effects[0].value == 4'000);
    CHECK(life.decisions[1].effects[0].value == 4'000);
}

TEST_CASE("a cost added later is shared once married") {
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / "portfolio-parts";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);
    REQUIRE(set_life(folder, "base", "", "current_age", "30"));
    REQUIRE(add_decision(folder, "Get married", "Wedding"));
    REQUIRE(set_life(folder, "default", "", "expense:Subscriptions", "1200"));
    const auto shared = [&] {
        const auto plan = life(folder, Holdings{}, std::nullopt);
        REQUIRE(plan);
        return effect(plan->decisions[0], "set:expense:Subscriptions", -1);
    };
    CHECK(shared() >= 180'000);
    REQUIRE(set_life(folder, "default", "Wedding", "set:expense:Subscriptions", ""));
    CHECK(shared() == -1);
    REQUIRE(set_life(folder, "default", "", "expense:Subscriptions", "2400"));
    CHECK(shared() == -1);
}

TEST_CASE("standings follow from what each set of ticks comes to") {
    const std::vector<std::string> items = {"no job", "raise", "wrong_growth", "right_growth_more", "nothing"};
    const auto trace_of = [](const Ticks& ticks) {
        const int job = ticks[0] ? 0 : ticks[1] ? 200 : 100;
        const int growth = ticks[3] ? 10 : ticks[2] ? 3 : 5;
        return Trace{.years = {{portfolio::Money{job}, portfolio::Money{growth}}}};
    };
    const auto none = find_standings(items, {false, false, false, false, false}, trace_of);
    CHECK_FALSE(none[0].is_moot);
    CHECK_FALSE(none[1].is_moot);
    CHECK(none[4].is_moot);
    CHECK(none[4].blocked_by.empty());

    const auto jobless = find_standings(items, {true, true, false, true, false}, trace_of);
    CHECK_FALSE(jobless[0].is_moot);
    CHECK(jobless[1].is_moot);
    CHECK(jobless[1].blocked_by == "no job");
    CHECK_FALSE(jobless[2].is_moot);
    CHECK(jobless[2].opposite == "right_growth_more");
    CHECK(jobless[3].opposite == "wrong_growth");
}

TEST_CASE("the reason a tick is moot is one that still counts") {
    const auto trace_of = [](const Ticks& ticks) {
        const int age = ticks[2] ? 0 : ticks[1] ? 39 : ticks[0] ? 34 : 36;
        return Trace{.years = {{portfolio::Money{age}, portfolio::Money{}}}};
    };
    const auto found = find_standings({"earlier", "later", "skip"}, {true, true, true}, trace_of);
    CHECK(found[0].blocked_by == "skip");
    CHECK(found[1].blocked_by == "skip");
    CHECK_FALSE(found[2].is_moot);
}
