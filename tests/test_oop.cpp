#include "core/csv.hpp"
#include "core/date.hpp"
#include "oop/allocation.hpp"
#include "oop/diff.hpp"
#include "oop/loader.hpp"
#include "oop/reconcile.hpp"

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <string_view>
#include <vector>

using namespace portfolio;

namespace {

constexpr std::string_view categories_csv =
    "category,group,asset_class\n"
    "U.S. Growth,Domestic Equity,Equities\n"
    "International Equity,Non Traditional Equity,Equities\n"
    "Bonds,,\n"
    "Cash & Substitutes,,\n";

constexpr std::string_view accounts_csv =
    "account,broker,tax_type\n"
    "Brokerage,Example Broker,taxable\n"
    "Plan,Example Plan,traditional\n";

constexpr std::string_view january_csv =
    "account,symbol,name,category,shares,price,value,note\n"
    "Brokerage,AAA,Alpha,U.S. Growth,10,100.00,,\n"
    "Brokerage,BBB,Beta,International Equity,5,20.00,,\n"
    "Brokerage,SAME,Same,U.S. Growth,1,1.00,,\n"
    "Brokerage,CASH,Cash,Cash & Substitutes,,,500.00,\n"
    "Plan,FUND,Plan Fund,International Equity,,,1000.00,\n";

constexpr std::string_view february_csv =
    "account,symbol,name,category,shares,price,value,note\n"
    "Brokerage,AAA,Alpha,U.S. Growth,12,110.00,,\n"
    "Brokerage,CCC,Gamma,U.S. Growth,1,50.00,,\n"
    "Brokerage,SAME,Same,U.S. Growth,1,1.00,,\n"
    "Brokerage,CASH,Cash,Cash & Substitutes,,,300.00,\n"
    "Plan,FUND,Plan Fund,International Equity,,,1100.00,\n";

oop::CategoryScheme scheme() {
    return oop::load_categories(parse_csv(categories_csv).value()).value();
}

std::expected<oop::Portfolio, std::string> load(std::string_view holdings_csv, std::string_view date) {
    return oop::load_portfolio(parse_csv(accounts_csv).value(), parse_csv(holdings_csv).value(), scheme(),
                               parse_date(date).value());
}

Money value_of(const std::vector<oop::Slice>& slices, std::string_view label) {
    for (const oop::Slice& slice : slices) {
        if (slice.label == label) {
            return slice.value;
        }
    }
    FAIL("no slice labelled " << label);
    return Money{};
}

Money sum(const std::vector<oop::Slice>& slices) {
    Money total;
    for (const oop::Slice& slice : slices) {
        total += slice.value;
    }
    return total;
}

const oop::Change& change_for(const oop::PortfolioDiff& result, std::string_view symbol) {
    for (const oop::Change& change : result.changes) {
        if (change.symbol == symbol) {
            return change;
        }
    }
    FAIL("no change for " << symbol);
    return result.changes.front();
}

std::string with_row(std::string_view row) {
    return std::string{"account,symbol,name,category,shares,price,value,note\n"} + std::string{row} + "\n";
}

}

TEST_CASE("portfolio loads and totals") {
    const auto portfolio = load(january_csv, "2026-01-01");
    REQUIRE(portfolio.has_value());
    CHECK(portfolio->accounts().size() == 2);
    CHECK(portfolio->value() == Money{260100});
    CHECK(portfolio->find_account("Brokerage")->value() == Money{160100});
    CHECK(portfolio->find_account("Plan")->tax_type() == oop::TaxType::Traditional);
}

TEST_CASE("rollups cover the whole portfolio") {
    const oop::CategoryScheme categories = scheme();
    const oop::Portfolio portfolio = load(january_csv, "2026-01-01").value();
    const Money total = portfolio.value();

    const std::vector<oop::Slice> category = oop::by_category(portfolio, categories);
    REQUIRE(category.size() == 4);
    CHECK(category[0].label == "U.S. Growth");
    CHECK(value_of(category, "U.S. Growth") == Money{100100});
    CHECK(value_of(category, "International Equity") == Money{110000});
    CHECK(value_of(category, "Bonds") == Money{0});
    CHECK(value_of(category, "Cash & Substitutes") == Money{50000});
    CHECK(sum(category) == total);

    const std::vector<oop::Slice> group = oop::by_group(portfolio, categories);
    REQUIRE(group.size() == 2);
    CHECK(value_of(group, "Domestic Equity") == Money{100100});
    CHECK(value_of(group, "Non Traditional Equity") == Money{110000});

    const std::vector<oop::Slice> asset_class = oop::by_asset_class(portfolio, categories);
    REQUIRE(asset_class.size() == 1);
    CHECK(value_of(asset_class, "Equities") == Money{210100});

    CHECK(sum(oop::by_account(portfolio)) == total);
    const std::vector<oop::Slice> tax = oop::by_tax_type(portfolio);
    CHECK(value_of(tax, "taxable") == Money{160100});
    CHECK(value_of(tax, "traditional") == Money{100000});
    CHECK(sum(tax) == total);
}

TEST_CASE("loader rejects inconsistent holdings") {
    CHECK_FALSE(load(with_row("Nowhere,AAA,,U.S. Growth,1,1.00,,"), "2026-01-01").has_value());
    CHECK_FALSE(load(with_row("Brokerage,AAA,,Made Up,1,1.00,,"), "2026-01-01").has_value());
    CHECK_FALSE(load(with_row("Brokerage,AAA,,U.S. Growth,1,1.00,5.00,"), "2026-01-01").has_value());
    CHECK_FALSE(load(with_row("Brokerage,AAA,,U.S. Growth,1,,,"), "2026-01-01").has_value());
    CHECK_FALSE(load(with_row("Brokerage,AAA,,U.S. Growth,,,,"), "2026-01-01").has_value());
    CHECK_FALSE(load(with_row("Brokerage,AAA,,U.S. Growth,x,1.00,,"), "2026-01-01").has_value());
    CHECK_FALSE(load(with_row("Brokerage,,,U.S. Growth,1,1.00,,"), "2026-01-01").has_value());

    const std::string duplicate =
        with_row("Brokerage,AAA,,U.S. Growth,1,1.00,,") + "Brokerage,AAA,,U.S. Growth,2,1.00,,\n";
    const auto result = load(duplicate, "2026-01-01");
    REQUIRE_FALSE(result.has_value());
    CHECK(result.error().find("line 3") != std::string::npos);
}

TEST_CASE("the same symbol may sit in two accounts") {
    const std::string both = with_row("Brokerage,AAA,,U.S. Growth,1,1.00,,") + "Plan,AAA,,U.S. Growth,,,2.00,\n";
    const auto portfolio = load(both, "2026-01-01");
    REQUIRE(portfolio.has_value());
    CHECK(portfolio->value() == Money{300});
}

TEST_CASE("diff separates market movement from activity") {
    const oop::Portfolio before = load(january_csv, "2026-01-01").value();
    const oop::Portfolio after = load(february_csv, "2026-02-01").value();
    const oop::PortfolioDiff result = oop::diff(before, after);

    CHECK(result.old_total == Money{260100});
    CHECK(result.new_total == Money{277100});
    CHECK(result.changes.size() == 5);

    const oop::Change& aaa = change_for(result, "AAA");
    CHECK(aaa.kind == oop::ChangeKind::SharesChanged);
    CHECK(aaa.market_effect == Money{10000});
    CHECK(aaa.activity_effect == Money{22000});

    const oop::Change& bbb = change_for(result, "BBB");
    CHECK(bbb.kind == oop::ChangeKind::Removed);
    CHECK(bbb.activity_effect == Money{-10000});

    const oop::Change& ccc = change_for(result, "CCC");
    CHECK(ccc.kind == oop::ChangeKind::Added);
    CHECK(ccc.activity_effect == Money{5000});

    const oop::Change& cash = change_for(result, "CASH");
    CHECK(cash.kind == oop::ChangeKind::ValueChanged);
    CHECK(cash.unattributed_effect == Money{-20000});

    const oop::Change& fund = change_for(result, "FUND");
    CHECK(fund.unattributed_effect == Money{10000});

    CHECK(result.market_total == Money{10000});
    CHECK(result.activity_total == Money{17000});
    CHECK(result.unattributed_total == Money{-10000});
    CHECK(result.market_total + result.activity_total + result.unattributed_total ==
          result.new_total - result.old_total);
}

TEST_CASE("diff of a snapshot against itself is empty") {
    const oop::Portfolio before = load(january_csv, "2026-01-01").value();
    const oop::Portfolio after = load(january_csv, "2026-01-01").value();
    const oop::PortfolioDiff result = oop::diff(before, after);
    CHECK(result.changes.empty());
    CHECK(result.market_total == Money{0});
    CHECK(result.activity_total == Money{0});
    CHECK(result.unattributed_total == Money{0});
}

TEST_CASE("a price-only move is all market") {
    const oop::Portfolio before = load(with_row("Brokerage,AAA,,U.S. Growth,10,100.00,,"), "2026-01-01").value();
    const oop::Portfolio after = load(with_row("Brokerage,AAA,,U.S. Growth,10,90.00,,"), "2026-02-01").value();
    const oop::PortfolioDiff result = oop::diff(before, after);
    REQUIRE(result.changes.size() == 1);
    CHECK(result.changes[0].kind == oop::ChangeKind::PriceChanged);
    CHECK(result.market_total == Money{-10000});
    CHECK(result.activity_total == Money{0});
}

TEST_CASE("reconciliation needs every non-market dollar explained") {
    const oop::Portfolio before = load(january_csv, "2026-01-01").value();
    const oop::Portfolio after = load(february_csv, "2026-02-01").value();
    const oop::PortfolioDiff changes = oop::diff(before, after);

    const oop::ReconcileReport untouched = oop::reconcile(changes, {});
    CHECK(untouched.items.size() == 5);
    CHECK(untouched.open_items == 5);
    CHECK(untouched.outstanding == Money{67000});
    CHECK_FALSE(untouched.reconciled());

    const std::string partial_csv =
        "account,symbol,reason,amount,note\n"
        "Brokerage,AAA,buy,220.00,\n"
        "Brokerage,BBB,sell,-100.00,\n"
        "Brokerage,CCC,buy,50.00,\n"
        "Brokerage,CASH,buy,-270.00,\n"
        "Brokerage,CASH,sell,100.00,\n"
        "Plan,FUND,contribution,60.00,\n";
    const std::vector<oop::Explanation> partial = oop::load_explanations(parse_csv(partial_csv).value()).value();
    const oop::ReconcileReport mostly = oop::reconcile(changes, partial);
    CHECK(mostly.open_items == 2);
    CHECK(mostly.outstanding == Money{7000});
    CHECK_FALSE(mostly.reconciled());

    const std::string rest_csv =
        "account,symbol,reason,amount,note\n"
        "Brokerage,CASH,withdrawal,-30.00,\n"
        "Plan,FUND,market,40.00,\n";
    std::vector<oop::Explanation> all = partial;
    for (const oop::Explanation& explanation : oop::load_explanations(parse_csv(rest_csv).value()).value()) {
        all.push_back(explanation);
    }
    const oop::ReconcileReport done = oop::reconcile(changes, all);
    CHECK(done.open_items == 0);
    CHECK(done.outstanding == Money{0});
    CHECK(done.reconciled());
}

TEST_CASE("reconciliation flags explanations that match nothing and bad rows") {
    const oop::Portfolio before = load(january_csv, "2026-01-01").value();
    const oop::PortfolioDiff unchanged = oop::diff(before, before);
    CHECK(oop::reconcile(unchanged, {}).reconciled());

    const std::string stray_csv = "account,symbol,reason,amount,note\nBrokerage,ZZZ,buy,5.00,\n";
    const oop::ReconcileReport stray =
        oop::reconcile(unchanged, oop::load_explanations(parse_csv(stray_csv).value()).value());
    CHECK(stray.unmatched.size() == 1);
    CHECK_FALSE(stray.reconciled());

    const std::string bad_reason = "account,symbol,reason,amount,note\nBrokerage,AAA,guess,5.00,\n";
    CHECK_FALSE(oop::load_explanations(parse_csv(bad_reason).value()).has_value());
    const std::string bad_amount = "account,symbol,reason,amount,note\nBrokerage,AAA,buy,lots,\n";
    CHECK_FALSE(oop::load_explanations(parse_csv(bad_amount).value()).has_value());
}

TEST_CASE("a renamed ticker is followed instead of sold and rebought") {
    const oop::Portfolio before = load(with_row("Brokerage,AAA,,U.S. Growth,10,100.00,,"), "2026-01-01").value();
    const oop::Portfolio after = load(with_row("Brokerage,AAB,,U.S. Growth,10,90.00,,"), "2026-02-01").value();

    const oop::PortfolioDiff unaware = oop::diff(before, after);
    CHECK(unaware.changes.size() == 2);
    CHECK(unaware.activity_total == Money{-10000});

    const oop::PortfolioDiff aware = oop::diff(before, after, {oop::Rename{"AAA", "AAB"}});
    REQUIRE(aware.changes.size() == 1);
    CHECK(aware.changes[0].symbol == "AAB");
    CHECK(aware.changes[0].old_symbol == "AAA");
    CHECK(aware.changes[0].kind == oop::ChangeKind::PriceChanged);
    CHECK(aware.market_total == Money{-10000});
    CHECK(aware.activity_total == Money{0});

    const oop::Portfolio flat = load(with_row("Brokerage,AAB,,U.S. Growth,10,100.00,,"), "2026-02-01").value();
    const oop::PortfolioDiff renamed_only = oop::diff(before, flat, {oop::Rename{"AAA", "AAB"}});
    REQUIRE(renamed_only.changes.size() == 1);
    CHECK(renamed_only.market_total == Money{0});
}
