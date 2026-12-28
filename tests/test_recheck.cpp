#include "app/life/edit.hpp"
#include "app/life/work_out.hpp"
#include "app/life/timing.hpp"
#include "app/life/recheck.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>
#include <format>
#include <fstream>
#include <random>
#include <string>
#include <vector>

using namespace portfolio;

namespace {

struct Plans {
    std::filesystem::path path = std::filesystem::temp_directory_path() / "portfolio-recheck";
    std::mt19937 random;

    explicit Plans(unsigned seed) : random(seed) { std::filesystem::create_directories(path); }

    int pick(int low, int high) { return low + static_cast<int>(random() % static_cast<unsigned>(high - low + 1)); }
    bool chance(int percent) { return pick(1, 100) <= percent; }

    std::vector<std::string> any_changes() {
        std::vector<std::string> lines;
        const auto maybe = [&](int percent, const std::string& item, int low, int high) {
            if (chance(percent)) {
                lines.push_back(std::format("{},{}", item, pick(low, high)));
            }
        };
        maybe(25, "set:pay", 0, 250'000);
        maybe(15, "from_savings", 0, 3'000'000);
        maybe(10, "comp", 30'000, 600'000);
        maybe(15, "add:pay", -20'000, 40'000);
        maybe(15, "set:retirement", 0, 40'000);
        maybe(15, "set:growth", -5, 12);
        maybe(30, "set:expense:Rent / owning", 0, 90'000);
        maybe(20, "set:expense:Food", 0, 30'000);
        maybe(15, "add:expense:Food", -3'000, 9'000);
        maybe(15, "add:expense:Boat", 0, 20'000);
        maybe(15, "spending", 40, 130);
        maybe(15, "benefit_cut", 0, 100);
        maybe(15, "partner_benefit", 0, 40'000);
        maybe(10, "health_until_65", 0, 20'000);
        maybe(15, "one_off", -200'000, 300'000);
        maybe(10, "market_drop", 0, 60);
        if (chance(15)) {
            lines.push_back(std::format("partner_comp,{}", pick(0, 300'000)));
            maybe(70, "partner_until", 30, 80);
            maybe(70, "partner_costs", 0, 40'000);
            maybe(50, "partner_savings", -50'000, 900'000);
        }
        if (chance(25)) {
            lines.push_back(std::format("partner_pay,{}", pick(0, 300'000)));
            maybe(50, "partner_until", 30, 80);
        }
        if (chance(15)) {
            lines.push_back(std::format("kids_daycare,{}", pick(0, 30'000)));
            maybe(70, "kids_school", 0, 20'000);
            maybe(50, "kids_tuition", 0, 70'000);
            maybe(70, "kids_college", 0, 80'000);
            maybe(60, "kids_count", 1, 8);
            maybe(60, "kids_apart", 0, 15);
        }
        if (chance(20)) {
            lines.push_back(std::format("asset_price,{}", pick(100'000, 3'000'000)));
            maybe(70, "asset_growth", -3, 6);
            maybe(70, "asset_down", 0, 100);
            maybe(70, "asset_rate", 0, 10);
            maybe(30, "asset_help", 0, 900'000);
        }
        return lines;
    }

    void write(int ticks = 0) {
        const std::vector<std::string> kinds = {"Something else", "Change jobs", "Become a teacher", "Retire / FI", "Have kids", "Social Security", "Get married"};
        std::ofstream file(path / "life.csv");
        file << "kind,name,item,value\n";
        const int now = pick(20, 70);
        file << "base,,current_age," << now << "\nbase,,end_age," << pick(now, 100) << "\n";
        const auto maybe = [&](int percent, const std::string& item, int low, int high) {
            if (chance(percent)) {
                file << "base,," << item << ',' << pick(low, high) << '\n';
            }
        };
        maybe(80, "growth", -3, 12);
        maybe(80, "raise", 0, 8);
        maybe(70, "creep", 0, 3);
        maybe(50, "tax_drag", 0, 40);
        maybe(50, "withdraw_tax", 0, 60);
        maybe(50, "crash", 0, 60);
        maybe(30, "married", 0, 1);
        maybe(50, "start", -50'000, 2'000'000);
        maybe(50, chance(50) ? "comp" : "pay", 0, 500'000);
        maybe(80, "expense:Rent / owning", 0, 60'000);
        maybe(80, "expense:Food", 0, 20'000);
        for (const char* bet : {"wrong_job_never", "wrong_job_late", "wrong_job_short", "wrong_job_less", "wrong_job_lost", "wrong_job_replaced", "wrong_marry_never",
                                "wrong_partner", "wrong_kids_early", "wrong_kids_cost", "wrong_health", "wrong_growth", "wrong_crash",
                                "wrong_inflation", "wrong_benefits", "wrong_divorce", "wrong_partner_stops", "wrong_parent", "wrong_old_care", "wrong_flat",
                                "wrong_home_cost", "wrong_creep", "right_job_early", "right_side", "right_college_less", "right_home_help", "right_creep_less",
                                "plan_b_partner_works", "plan_b_early_home", "plan_b_wait_home", "plan_b_cheaper_home", "right_job_more", "right_partner_more", "right_windfall", "right_growth_more",
                                "right_inflation_less", "plan_b_spend_less", "plan_b_spend_more", "plan_b_leave_less", "plan_b_skip_home", "plan_b_cap_rent", "plan_b_retire"}) {
            maybe(ticks, bet, 1, 1);
        }
        maybe(ticks, "plan_b_rent", 0, 60'000);
        maybe(ticks, "plan_b_retire_age", 30, 90);
        for (int i = 0, count = pick(0, 7); i < count; ++i) {
            const std::string name = std::format("D{}", i);
            file << "decision," << name << ",," << kinds[static_cast<std::size_t>(pick(0, 6))] << '\n';
            file << "decision," << name << ",on," << (chance(85) ? 1 : 0) << '\n';
            if (chance(90)) {
                file << "decision," << name << ",from_age," << pick(18, 100) << '\n';
            }
            if (chance(20)) {
                file << "decision," << name << ",until_age," << pick(18, 100) << '\n';
            } else if (chance(20)) {
                file << "decision," << name << ",for_years," << pick(1, 30) << '\n';
            } else if (chance(20)) {
                const int other = pick(0, count - 1);
                file << "decision," << name << ",until_decision," << (other == i ? "" : std::format("D{}", other)) << '\n';
            }
            for (const std::string& line : any_changes()) {
                file << "decision," << name << ',' << line << '\n';
            }
        }
    }
};

}

TEST_CASE("a second working-out agrees with the first on random plans, every year") {
    for (unsigned seed = 1; seed <= 400; ++seed) {
        Plans plans(seed);
        plans.write();
        const app::Holdings today{Money{plans.pick(0, 50'000'000)}, Money{plans.pick(0, 20'000'000)}, 0.8, Money{plans.pick(0, 3'000'000)}};
        const auto life = app::life(plans.path, today, std::nullopt);
        INFO("seed " << seed << (life ? "" : ": " + life.error()));
        REQUIRE(life);
        INFO("first differs at " << life->mistake.value_or(0));
        CHECK_FALSE(life->mistake);
    }
}

TEST_CASE("a second working-out agrees with the first on random plans with random bets ticked") {
    for (unsigned seed = 1; seed <= 400; ++seed) {
        Plans plans(seed);
        plans.write(20);
        const app::Holdings today{Money{plans.pick(0, 50'000'000)}, Money{plans.pick(0, 20'000'000)}, 0.8, Money{plans.pick(0, 3'000'000)}};
        const auto life = app::life(plans.path, today, std::nullopt);
        INFO("seed " << seed << (life ? "" : ": " + life.error()));
        REQUIRE(life);
        INFO("first differs at " << life->mistake.value_or(0));
        CHECK_FALSE(life->mistake);
        if (life->risks.as_ticked != nullptr) {
            CHECK(life->risks.as_ticked->steps.back().runs_out == life->risks.with_plan_b.runs_out);
        }
    }
}

TEST_CASE("filling a plan in a second time changes nothing") {
    for (unsigned seed = 1; seed <= 400; ++seed) {
        Plans plans(seed);
        plans.write();
        const auto life = app::life(plans.path, {Money{20'000'000}, Money{5'000'000}, 0.8, Money{1'000'000}}, std::nullopt);
        REQUIRE(life);
        app::Life again = *life;
        (void)app::lay_out(again);
        for (std::size_t i = 0; i < life->decisions.size(); ++i) {
            const app::Decision& before = life->decisions[i];
            const app::Decision& after = again.decisions[i];
            INFO("seed " << seed << ", " << before.name);
            CHECK(before.until_age == after.until_age);
            CHECK(before.effects.size() == after.effects.size());
            for (const app::LifeValue& value : before.effects) {
                INFO(value.item);
                CHECK(app::effect(after, value.item, -1) == value.value);
            }
        }
    }
}

TEST_CASE("stopping work at the earliest age it gives is what a plan with that age typed gives too") {
    int tried = 0;
    for (unsigned seed = 1; seed <= 400; ++seed) {
        Plans plans(seed);
        plans.write();
        const app::Holdings today{Money{plans.pick(0, 50'000'000)}, Money{plans.pick(0, 20'000'000)}, 0.8, Money{plans.pick(0, 3'000'000)}};
        const auto before = app::life(plans.path, today, std::nullopt);
        REQUIRE(before);
        for (const app::Decision& decision : before->decisions) {
            const auto starts_with_it = [&](const app::Decision& other) { return other.name != decision.name && other.is_on && other.from_age == decision.earliest; };
            const bool is_tied = std::any_of(before->decisions.begin(), before->decisions.end(), starts_with_it);
            if (!decision.is_on || !decision.is_job || !decision.earliest || is_tied) {
                continue;
            }
            INFO("seed " << seed << ", " << decision.name << " at " << *decision.earliest);
            plans = Plans(seed);
            plans.write();
            REQUIRE(app::set_life(plans.path, "decision", decision.name, "from_savings", ""));
            REQUIRE(app::set_life(plans.path, "decision", decision.name, "from_age", std::to_string(*decision.earliest)));
            const auto after = app::life(plans.path, today, std::nullopt);
            REQUIRE(after);
            CHECK_FALSE(after->steps.back().runs_out);
            for (const app::Decision& moved : after->decisions) {
                if (moved.name == decision.name) {
                    CHECK(moved.earliest == decision.earliest);
                }
            }
            ++tried;
        }
    }
    CHECK(tried > 50);
}

TEST_CASE("the second working-out notices a wrong year") {
    Plans plans(7);
    plans.write();
    const app::Holdings today{Money{30'000'000}, Money{10'000'000}, 0.8, Money{}};
    const auto life = app::life(plans.path, today, std::nullopt);
    REQUIRE(life);
    REQUIRE(life->steps.back().years.size() > 3);
    for (Money app::LifeYear::*part : {&app::LifeYear::pay_today, &app::LifeYear::housing_today, &app::LifeYear::costs_today,
                                       &app::LifeYear::net_worth, &app::LifeYear::assets, &app::LifeYear::contributed_today}) {
        app::LifeStep wrong = life->steps.back();
        wrong.years[2].*part += Money{500};
        CHECK(app::recheck(*life, wrong, today) == wrong.years[2].age);
    }
}
