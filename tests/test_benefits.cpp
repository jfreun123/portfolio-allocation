#include "app/life/edit.hpp"
#include "app/life/work_out.hpp"
#include "app/benefits.hpp"
#include "app/life/life.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <filesystem>
#include <vector>

using namespace portfolio;

TEST_CASE("the benefit formula, by hand") {
    const Money average{5'825 * 1'200};
    CHECK(std::abs(app::yearly_benefit(std::vector<Money>(35, average)).cents - 260'988 * 12) <= 12);
    CHECK(app::yearly_benefit({}) == Money{});
    CHECK(app::yearly_benefit(std::vector<Money>(35, Money{100'000'000})) == app::yearly_benefit(std::vector<Money>(50, Money{18'450'000})));
    CHECK(app::yearly_benefit(std::vector<Money>(20, average)) < app::yearly_benefit(std::vector<Money>(35, average)));
}

TEST_CASE("claiming early loses and waiting gains") {
    CHECK(std::abs(app::claim_factor(62) - 0.70) < 1e-9);
    CHECK(std::abs(app::claim_factor(64) - 0.80) < 1e-9);
    CHECK(app::claim_factor(67) == 1.0);
    CHECK(std::abs(app::claim_factor(70) - 1.24) < 1e-9);
    CHECK(app::claim_factor(75) == app::claim_factor(70));
}

TEST_CASE("Social Security follows the pay on the path, for both people, less the cut") {
    const std::filesystem::path path = std::filesystem::temp_directory_path() / "portfolio-benefits";
    std::filesystem::remove_all(path);
    std::filesystem::create_directories(path);
    const auto base = [&](const char* item, const char* value) { REQUIRE(app::set_life(path, "base", "", item, value)); };
    const auto decide = [&](const char* name, const char* item, const char* value) {
        REQUIRE(app::set_life(path, "decision", name, item, value));
    };
    base("current_age", "30");
    base("comp", "100000");
    base("raise", "0");
    REQUIRE(app::add_decision(path, "Retire / FI", "Retire"));
    REQUIRE(app::add_decision(path, "Social Security", "Benefits"));
    decide("Retire", "from_age", "50");
    const auto read = [&] { return *app::life(path, app::Holdings{Money{100'000'000}, Money{}, 1.0, Money{}}, std::nullopt); };
    const auto effect = [&](std::size_t index, const char* item) {
        for (const app::LifeValue& value : read().decisions[index].effects) {
            if (value.item == item) {
                return value.value;
            }
        }
        return std::int64_t{-1};
    };
    const std::int64_t own = app::yearly_benefit(std::vector<Money>(20, Money{10'000'000})).cents;
    CHECK(effect(1, "benefit_cut") == 3'300);
    CHECK(std::abs(effect(1, "add:pay") - own * 67 / 100) <= 1);
    CHECK(effect(1, "partner_benefit") == 0);
    decide("Benefits", "benefit_cut", "0");
    CHECK(effect(1, "add:pay") == own);
    decide("Benefits", "from_age", "62");
    CHECK(std::abs(effect(1, "add:pay") - own * 70 / 100) <= 1);
    decide("Benefits", "from_age", "67");
    decide("Retire", "from_age", "60");
    CHECK(effect(1, "add:pay") == app::yearly_benefit(std::vector<Money>(30, Money{10'000'000})).cents);

    REQUIRE(app::add_decision(path, "Get married", "Marry"));
    decide("Marry", "partner_comp", "50000");
    decide("Marry", "partner_until", "60");
    const std::int64_t theirs = app::yearly_benefit(std::vector<Money>(30, Money{5'000'000})).cents;
    CHECK(effect(1, "partner_benefit") == theirs);
    decide("Marry", "partner_comp", "0");
    CHECK(std::abs(effect(1, "partner_benefit") - effect(1, "add:pay") / 2) <= 1);
    const app::Life life = read();
    CHECK(life.steps.back().years[37].pay_today.cents == effect(1, "add:pay") + effect(1, "partner_benefit"));
    CHECK_FALSE(life.mistake);
    decide("Benefits", "add:pay", "9000");
    CHECK(effect(1, "add:pay") == 900'000);
}
