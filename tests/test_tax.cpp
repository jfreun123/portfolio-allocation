#include "app/tax.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace portfolio;

TEST_CASE("pay after tax adds up, by hand, for a single person in New York City") {
    const app::Paycheck pay = app::paycheck(Money{20'000'000}, {});
    CHECK(pay.federal == Money{3'673'400});
    CHECK(pay.city == Money{731'709});
    CHECK(pay.payroll == Money{1'143'900 + 290'000 + 41'191 + 3'120});
    CHECK(pay.own_401k == Money{1'200'000});
    CHECK(pay.match == Money{1'200'000});
    CHECK(pay.state > Money{1'100'000});
    CHECK(pay.state < Money{1'160'000});
    CHECK(pay.take_home == pay.total - pay.federal - pay.state - pay.city - pay.payroll - pay.own_401k);
}

TEST_CASE("more pay always leaves more, and total pay can be worked back from what is left") {
    for (const bool is_married : {false, true}) {
        const app::PayRules rules{is_married, 0.06, 0.06};
        Money before{-1};
        for (std::int64_t dollars = 0; dollars <= 1'000'000; dollars += 2'500) {
            const Money left = app::paycheck(Money{dollars * 100}, rules).take_home;
            CHECK(before < left);
            before = left;
        }
        for (const std::int64_t dollars : {40'000, 100'000, 400'000, 1'000'000}) {
            const Money total{dollars * 100};
            const Money back = app::total_for(app::paycheck(total, rules).take_home, rules);
            CHECK(std::abs(back.cents - total.cents) < 1'000);
        }
    }
    CHECK(app::total_for(Money{}, {}) == Money{});
    CHECK(app::paycheck(Money{20'000'000}, {true}).take_home > app::paycheck(Money{20'000'000}, {}).take_home);
    CHECK(app::paycheck(Money{100'000'000}, {}).own_401k == Money{2'450'000});
}

TEST_CASE("marrying adds a partner's pay less the change in tax, with payroll tax for each person") {
    const auto left = [](std::int64_t dollars, bool is_married) {
        return app::paycheck(Money{dollars * 100}, {is_married, 0.06, 0.06}).take_home.cents;
    };
    const auto adds = [](std::int64_t own, std::int64_t partner) {
        return app::partner_adds(Money{own * 100}, Money{partner * 100}, {false, 0.06, 0.06});
    };
    CHECK(std::abs(adds(80'000, 80'000).take_home.cents - left(80'000, false)) < 50'000);
    CHECK(adds(80'000, 80'000).saved == Money{960'000});
    CHECK(adds(0, 80'000).take_home.cents == left(80'000, true));
    CHECK(adds(200'000, 0).take_home.cents == left(200'000, true) - left(200'000, false));
    CHECK(adds(0, 0).take_home == Money{});
    CHECK(adds(500'000, 0).tax_saved == adds(500'000, 0).take_home);
    CHECK(adds(500'000, 80'000).tax_saved.cents == adds(500'000, 80'000).take_home.cents - left(80'000, false));
    CHECK(adds(600'000, 600'000).tax_saved < Money{});
    CHECK(adds(500'000, 80'000).take_home.cents - adds(500'000, 0).take_home.cents < adds(80'000, 80'000).take_home.cents);
    const std::int64_t capped = app::paycheck(Money{36'000'000}, {true}).payroll.cents;
    CHECK(capped < 2 * app::paycheck(Money{18'000'000}, {true}).payroll.cents);
    const app::Paycheck half = app::paycheck(Money{18'000'000}, {true, 0.06, 0.06});
    const app::Paycheck both = app::paycheck(Money{36'000'000}, {true, 0.06, 0.06});
    const std::int64_t joint = 36'000'000 - (both.federal + both.state + both.city).cents - 2 * half.payroll.cents -
                               2 * half.own_401k.cents - 99'000;
    CHECK(adds(180'000, 180'000).take_home.cents == joint - left(180'000, false));
}

TEST_CASE("mortgage interest saves federal tax once it beats the standard deduction") {
    const app::PayRules joint{true, 0.06, 0.06};
    const auto saved = [&](std::int64_t pay, std::int64_t interest, double prices) {
        return app::tax_saved_by_interest(Money{pay * 100}, Money{interest * 100}, prices, joint);
    };
    CHECK(saved(500'000, 40'000, 1.0) == Money{569'600});
    CHECK(saved(500'000, 40'000, 2.0) == Money{409'600});
    CHECK(saved(500'000, 5'000, 1.0) == Money{});
    CHECK(saved(500'000, 0, 1.0) == Money{});
    CHECK(saved(0, 40'000, 1.0) == Money{});
    CHECK(saved(1'000'000, 50'000, 1.0) == Money{908'600});
}
