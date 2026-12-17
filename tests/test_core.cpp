#include "core/csv.hpp"
#include "core/date.hpp"
#include "core/money.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace portfolio;

TEST_CASE("money parses common broker formats") {
    CHECK(parse_money("12345.67").value() == Money{1234567});
    CHECK(parse_money("$12,345.67").value() == Money{1234567});
    CHECK(parse_money("-$5.5").value() == Money{-550});
    CHECK(parse_money("82").value() == Money{8200});
    CHECK(parse_money("1.005").value() == Money{101});
    CHECK_FALSE(parse_money("").has_value());
    CHECK_FALSE(parse_money("abc").has_value());
    CHECK_FALSE(parse_money("1.2.3").has_value());
}

TEST_CASE("quantities and prices keep four decimals") {
    CHECK(parse_quantity("12.3456").value() == Quantity{123456});
    CHECK(parse_quantity("1,234.5678").value() == Quantity{12345678});
    CHECK(parse_quantity("93").value() == Quantity{930000});
    CHECK(parse_price("$123.45").value() == Price{1234500});
    CHECK(parse_price("7.18255").value() == Price{71826});
}

TEST_CASE("market value rounds to the nearest cent") {
    CHECK(market_value(Quantity{123456}, Price{1234500}) == Money{152406});
    CHECK(market_value(Quantity{10000}, Price{10050}) == Money{101});
    CHECK(market_value(Quantity{-10000}, Price{10050}) == Money{-101});
    CHECK(market_value(Quantity{0}, Price{1234500}) == Money{0});
}

TEST_CASE("formatting") {
    CHECK(format_money(Money{12345678}) == "$123,456.78");
    CHECK(format_money(Money{372}) == "$3.72");
    CHECK(format_money(Money{-123456}) == "-$1,234.56");
    CHECK(format_signed_money(Money{10000}) == "+$100.00");
    CHECK(format_signed_money(Money{0}) == "$0.00");
    CHECK(format_quantity(Quantity{12345678}) == "1,234.5678");
    CHECK(format_price(Price{1234500}) == "$123.45");
    CHECK(format_price(Price{71826}) == "$7.1826");
    CHECK(format_percent(Money{54}, Money{1000}) == "5.4%");
    CHECK(format_percent(Money{1}, Money{0}) == "0.0%");
}

TEST_CASE("csv handles quotes, escapes and line endings") {
    const auto table = parse_csv("name,note\r\n\"CEFs, M REITS\",\"say \"\"hi\"\"\"\r\n\r\nplain , spaced \n");
    REQUIRE(table.has_value());
    REQUIRE(table->rows.size() == 2);
    CHECK(table->rows[0][0] == "CEFs, M REITS");
    CHECK(table->rows[0][1] == "say \"hi\"");
    CHECK(table->rows[1][0] == "plain");
    CHECK(table->rows[1][1] == "spaced");
    CHECK(table->column("note").value() == 1);
    CHECK_FALSE(table->column("missing").has_value());
}

TEST_CASE("csv rejects malformed input") {
    CHECK_FALSE(parse_csv("").has_value());
    CHECK_FALSE(parse_csv("a,b\n1\n").has_value());
    CHECK_FALSE(parse_csv("a,b\n\"open,2\n").has_value());
}

TEST_CASE("dates round trip and reject nonsense") {
    const auto date = parse_date("2026-08-19");
    REQUIRE(date.has_value());
    CHECK(format_date(*date) == "2026-08-19");
    CHECK(parse_date("2026-01-01").value() < parse_date("2026-02-01").value());
    CHECK_FALSE(parse_date("2026-02-30").has_value());
    CHECK_FALSE(parse_date("2026/08/19").has_value());
    CHECK_FALSE(parse_date("20260819").has_value());
}
