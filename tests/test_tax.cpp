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
