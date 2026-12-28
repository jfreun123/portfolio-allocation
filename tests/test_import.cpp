#include "core/csv.hpp"
#include "core/date.hpp"
#include "import/fidelity.hpp"
#include "import/parse_export.hpp"
#include "import/schwab.hpp"
#include "oop/import.hpp"
#include "oop/loader.hpp"

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <string_view>

using namespace portfolio;

namespace {

constexpr std::string_view export_csv =
    "\"Positions for All-Accounts as of 09:22 PM ET, 03/05/2026\"\n"
    "\n"
    "\"Roth_IRA ...111\"\n"
    "\"Symbol\",\"Description\",\"Qty (Quantity)\",\"Price\",\"Price Chng $ (Price Change $)\","
    "\"Mkt Val (Market Value)\",\"Cost Basis\",\"Asset Type\",\n"
    "\"AAA\",\"ALPHA CORP\",\"10.5\",\"100.00\",\"0.10\",\"$1,050.00\",\"$900.00\",\"Equity\",\n"
    "\"Cash & Cash Investments\",\"--\",\"--\",\"--\",\"--\",\"$25.00\",\"--\",\"Cash and Money Market\",\n"
    "\"Positions Total\",\"\",\"--\",\"--\",\"--\",\"$1,075.00\",\"$900.00\",\"--\",\n"
    "\n"
    "\"Brokerage ...222\"\n"
    "\"Symbol\",\"Description\",\"Qty (Quantity)\",\"Price\",\"Price Chng $ (Price Change $)\","
    "\"Mkt Val (Market Value)\",\"Cost Basis\",\"Asset Type\",\n"
    "\"AAA\",\"ALPHA CORP\",\"1,000\",\"100.00\",\"0.10\",\"$100,000.00\",\"$90,000.00\",\"Equity\",\n"
    "\"NEW\",\"NEW CO, INC\",\"2\",\"5.2512\",\"0.00\",\"$10.50\",\"$11.00\",\"Equity\",\n"
    "\"Positions Total\",\"\",\"--\",\"--\",\"--\",\"$100,010.50\",\"$90,011.00\",\"--\",\n";

constexpr std::string_view categories_csv =
    "category,group,asset_class\n"
    "U.S. Growth,Domestic Equity,Equities\n"
    "Cash & Substitutes,,\n";

constexpr std::string_view accounts_csv =
    "account,broker,tax_type\n"
    "Roth IRA,Schwab,roth\n"
    "Brokerage,Schwab,taxable\n"
    "Plan,Fidelity,traditional\n";

constexpr std::string_view previous_csv =
    "account,symbol,name,category,shares,price,value,note\n"
    "Brokerage,OLD,Old Co,U.S. Growth,1,1.00,,\n"
    "Plan,FUND,Plan Fund,U.S. Growth,,,500.00,\n";

constexpr std::string_view securities_csv =
    "symbol,category,note\n"
    "AAA,U.S. Growth,core holding\n"
    "NEW,U.S. Growth,\n"
    "CASH,Cash & Substitutes,\n";

oop::CategoryScheme scheme() {
    return oop::load_categories(parse_csv(categories_csv).value()).value();
}

}

TEST_CASE("schwab export parses accounts, positions and totals") {
    const auto exported = schwab::parse_positions(export_csv);
    REQUIRE(exported.has_value());
    CHECK(format_date(exported->as_of) == "2026-03-05");
    REQUIRE(exported->accounts.size() == 2);

    const broker::Account& roth = exported->accounts[0];
    CHECK(roth.name == "Roth IRA");
    REQUIRE(roth.positions.size() == 2);
    CHECK(roth.positions[0].symbol == "AAA");
    CHECK(roth.positions[0].shares.value() == Quantity{105000});
    CHECK(roth.positions[0].price.value() == Price{1000000});
    CHECK(roth.positions[0].market_value == Money{105000});
    CHECK(roth.positions[0].cost_basis.value() == Money{90000});
    CHECK(roth.positions[1].is_cash);
    CHECK_FALSE(roth.positions[1].shares.has_value());
    CHECK_FALSE(roth.positions[1].cost_basis.has_value());
    CHECK(roth.reported_total.value() == Money{107500});

    const broker::Account& brokerage = exported->accounts[1];
    CHECK(brokerage.name == "Brokerage");
    CHECK(brokerage.positions[0].shares.value() == Quantity{10000000});
    CHECK(brokerage.positions[1].description == "NEW CO, INC");
    CHECK(brokerage.positions[1].price.value() == Price{52512});
}

TEST_CASE("schwab parser rejects other files") {
    CHECK_FALSE(schwab::parse_positions("").has_value());
    CHECK_FALSE(schwab::parse_positions("account,symbol\nA,B\n").has_value());
    CHECK_FALSE(
        schwab::parse_positions("\"Positions for X as of 09:22 PM ET, 03/05/2026\"\n\"Acct\"\n\"Symbol\",\"Price\",\n")
            .has_value());
}

TEST_CASE("import builds a snapshot and carries other accounts forward") {
    const oop::CategoryScheme categories = scheme();
    const broker::Export exported = schwab::parse_positions(export_csv).value();
    const CsvTable accounts = parse_csv(accounts_csv).value();
    const oop::Portfolio previous =
        oop::load_portfolio(accounts, parse_csv(previous_csv).value(), categories, parse_date("2026-01-01").value())
            .value();
    const auto securities = oop::load_securities(parse_csv(securities_csv).value()).value();

    const auto outcome = oop::import_positions(exported, accounts, securities, categories, &previous);
    REQUIRE(outcome.has_value());
    const oop::Portfolio& portfolio = outcome->portfolio;

    CHECK(outcome->warnings.empty());
    REQUIRE(outcome->carried_forward.size() == 1);
    CHECK(outcome->carried_forward[0] == "Plan");

    CHECK(portfolio.find_account("Roth IRA")->value() == Money{107500});
    CHECK(portfolio.find_account("Brokerage")->value() == Money{10001050});
    CHECK(portfolio.find_account("Brokerage")->find("OLD") == nullptr);
    CHECK(portfolio.find_account("Plan")->value() == Money{50000});

    const oop::Holding* aaa = portfolio.find_account("Roth IRA")->find("AAA");
    REQUIRE(aaa != nullptr);
    CHECK(aaa->note() == "core holding");
    CHECK(aaa->cost_basis().value() == Money{90000});
    CHECK(portfolio.find_account("Roth IRA")->find("CASH")->value() == Money{2500});

    const auto reloaded =
        oop::load_portfolio(accounts, parse_csv(oop::to_holdings_csv(portfolio)).value(), categories, exported.as_of);
    REQUIRE(reloaded.has_value());
    CHECK(reloaded->value() == portfolio.value());
    CHECK(reloaded->find_account("Roth IRA")->find("AAA")->cost_basis().value() == Money{90000});
    CHECK(reloaded->find_account("Brokerage")->find("NEW")->name() == "NEW CO, INC");
}

TEST_CASE("import refuses symbols with no category and unknown accounts") {
    const oop::CategoryScheme categories = scheme();
    const broker::Export exported = schwab::parse_positions(export_csv).value();
    const CsvTable accounts = parse_csv(accounts_csv).value();

    const auto known = oop::load_securities(parse_csv("symbol,category,note\nAAA,U.S. Growth,\n").value()).value();
    const auto missing = oop::import_positions(exported, accounts, known, categories, nullptr);
    REQUIRE_FALSE(missing.has_value());
    CHECK(missing.error().find("CASH, NEW") != std::string::npos);

    const auto securities = oop::load_securities(parse_csv(securities_csv).value()).value();
    const CsvTable one_account = parse_csv("account,broker,tax_type\nRoth IRA,Schwab,roth\n").value();
    const auto unknown = oop::import_positions(exported, one_account, securities, categories, nullptr);
    REQUIRE_FALSE(unknown.has_value());
    CHECK(unknown.error().find("Brokerage") != std::string::npos);
}

TEST_CASE("import warns when Schwab's totals disagree with shares times price") {
    const oop::CategoryScheme categories = scheme();
    std::string text{export_csv};
    const std::string reported = "\"$1,050.00\"";
    text.replace(text.find(reported), reported.size(), "\"$1,060.00\"");
    const broker::Export exported = schwab::parse_positions(text).value();
    const auto securities = oop::load_securities(parse_csv(securities_csv).value()).value();

    const auto outcome =
        oop::import_positions(exported, parse_csv(accounts_csv).value(), securities, categories, nullptr);
    REQUIRE(outcome.has_value());
    REQUIRE(outcome->warnings.size() == 1);
    CHECK(outcome->warnings[0].find("AAA") != std::string::npos);
}

TEST_CASE("fidelity export parses and maps to an account by import_name") {
    const std::string_view fidelity_csv =
        "Account number,Account name,Symbol,Description,Quantity,Last price,Last price change,Current value,"
        "Cost basis total,Average cost basis,Type\n"
        "1234X,EXAMPLE EMPLOYER LLC,FUND,PLAN FUND R6,10.5,$20.00,+$0.35,$210.00,$200.00,$19.05,,\n"
        "1234X,EXAMPLE EMPLOYER LLC,OTHR,OTHER FUND,3,$15.9568,+$0.01,$47.87,$50.00,$16.67,,\n"
        "\n"
        "\"A disclaimer paragraph, with commas.\"\n"
        "\n"
        "\"Date downloaded Mar-05-2026 at 9:23 p.m ET\"\n";

    const auto exported = broker::parse_export(fidelity_csv);
    REQUIRE(exported.has_value());
    CHECK(exported->source == "Fidelity");
    CHECK(format_date(exported->as_of) == "2026-03-05");
    REQUIRE(exported->accounts.size() == 1);
    CHECK(exported->accounts[0].name == "EXAMPLE EMPLOYER LLC");
    REQUIRE(exported->accounts[0].positions.size() == 2);
    CHECK(exported->accounts[0].positions[0].shares.value() == Quantity{105000});
    CHECK(exported->accounts[0].positions[1].price.value() == Price{159568});
    CHECK(exported->accounts[0].positions[1].cost_basis.value() == Money{5000});

    const oop::CategoryScheme categories = scheme();
    const CsvTable accounts = parse_csv("account,broker,tax_type,import_name\n"
                                        "Brokerage,Schwab,taxable,\n"
                                        "Plan,Fidelity,traditional,EXAMPLE EMPLOYER LLC\n")
                                  .value();
    const oop::Portfolio same_day =
        oop::load_portfolio(accounts,
                            parse_csv("account,symbol,name,category,shares,price,value,note\n"
                                      "Brokerage,AAA,Alpha,U.S. Growth,1,100.00,,\n"
                                      "Plan,FUND,Plan Fund,U.S. Growth,,,150.00,\n")
                                .value(),
                            categories, exported->as_of)
            .value();
    const auto securities =
        oop::load_securities(parse_csv("symbol,category,note\nFUND,U.S. Growth,\nOTHR,U.S. Growth,\n").value()).value();

    const auto outcome = oop::import_positions(*exported, accounts, securities, categories, &same_day);
    REQUIRE(outcome.has_value());
    CHECK(outcome->warnings.empty());
    CHECK(outcome->portfolio.find_account("Plan")->value() == Money{25787});
    CHECK(outcome->portfolio.find_account("Brokerage")->value() == Money{10000});
    REQUIRE(outcome->carried_forward.size() == 1);
    CHECK(outcome->carried_forward[0] == "Brokerage");
}

TEST_CASE("unrecognised files are rejected") {
    CHECK_FALSE(broker::parse_export("symbol,shares\nAAA,1\n").has_value());
    CHECK_FALSE(broker::parse_export("Account number,Account name,Symbol\n1,A,B\n").has_value());
}

TEST_CASE("the neutral positions format imports like any broker export") {
    const std::string_view positions_csv =
        "date,account,symbol,description,shares,price,value,cost_basis\n"
        "2026-03-05,Brokerage,AAA,Alpha Corp,12,115.00,,1250.00\n"
        "2026-03-05,Brokerage,CASH,Cash,,,350.00,\n"
        "2026-03-05,Plan,FUND,Plan Fund,,,1150.00,\n";
    const auto exported = broker::parse_export(positions_csv);
    REQUIRE(exported.has_value());
    CHECK(format_date(exported->as_of) == "2026-03-05");
    REQUIRE(exported->accounts.size() == 2);
    CHECK(exported->accounts[0].positions[0].market_value == Money{138000});
    CHECK(exported->accounts[0].positions[0].cost_basis.value() == Money{125000});
    CHECK(exported->accounts[0].positions[1].is_cash);
    CHECK(exported->accounts[1].positions[0].market_value == Money{115000});

    const oop::CategoryScheme categories = scheme();
    const auto securities = oop::load_securities(
                                parse_csv("symbol,category,note\nAAA,U.S. Growth,\nFUND,U.S. Growth,\n"
                                          "CASH,Cash & Substitutes,\n")
                                    .value())
                                .value();
    const auto outcome =
        oop::import_positions(*exported, parse_csv(accounts_csv).value(), securities, categories, nullptr);
    REQUIRE(outcome.has_value());
    CHECK(outcome->portfolio.value() == Money{288000});

    const std::string_view mixed_dates =
        "date,account,symbol,description,shares,price,value,cost_basis\n"
        "2026-03-05,Brokerage,AAA,,1,1.00,,\n"
        "2026-03-06,Brokerage,BBB,,1,1.00,,\n";
    CHECK_FALSE(broker::parse_export(mixed_dates).has_value());
    const std::string_view empty_row =
        "date,account,symbol,description,shares,price,value,cost_basis\n2026-03-05,Brokerage,AAA,,,,,\n";
    CHECK_FALSE(broker::parse_export(empty_row).has_value());
}

TEST_CASE("a symbol reported under another name is stored under its own") {
    const oop::CategoryScheme categories = scheme();
    const auto exported = broker::parse_export("date,account,symbol,description,shares,price,value,cost_basis\n"
                                               "2026-03-05,Brokerage,X9ZZ,Alpha Corp,2,100.00,,\n")
                              .value();
    const auto securities = oop::load_securities(parse_csv("symbol,category,note,formerly,import_symbol\n"
                                                           "AAA,U.S. Growth,,,X1|X9ZZ\n")
                                                     .value())
                                .value();
    const auto outcome =
        oop::import_positions(exported, parse_csv(accounts_csv).value(), securities, categories, nullptr);
    REQUIRE(outcome.has_value());
    CHECK(outcome->portfolio.find_account("Brokerage")->find("AAA") != nullptr);
    CHECK(outcome->portfolio.find_account("Brokerage")->find("X9ZZ") == nullptr);
    CHECK(oop::find_security(securities, "X1")->symbol == "AAA");
    CHECK(oop::find_security(securities, "X") == nullptr);
}
