/*
 * Fixed-point money types. Money is whole cents; Quantity and Price carry
 * four decimal places. All arithmetic is integer, so totals always add up
 * exactly and never drift the way floating-point sums do.
 */
#pragma once

#include <compare>
#include <cstdint>
#include <expected>
#include <string>
#include <string_view>

namespace portfolio {

struct Money {
    std::int64_t cents = 0;

    constexpr Money& operator+=(Money other) {
        cents += other.cents;
        return *this;
    }

    friend constexpr Money operator+(Money a, Money b) { return Money{a.cents + b.cents}; }
    friend constexpr Money operator-(Money a, Money b) { return Money{a.cents - b.cents}; }
    friend constexpr auto operator<=>(Money, Money) = default;
};

struct Quantity {
    std::int64_t ten_thousandths = 0;

    friend constexpr auto operator<=>(Quantity, Quantity) = default;
};

struct Price {
    std::int64_t ten_thousandths = 0;

    friend constexpr auto operator<=>(Price, Price) = default;
};

constexpr Money market_value(Quantity shares, Price price) {
    __int128 product = shares.ten_thousandths;
    product *= price.ten_thousandths;
    const __int128 scale = 1'000'000;
    const __int128 half = product >= 0 ? scale / 2 : -(scale / 2);
    const __int128 rounded = (product + half) / scale;
    return Money{static_cast<std::int64_t>(rounded)};
}

std::expected<Money, std::string> parse_money(std::string_view text);
std::expected<Quantity, std::string> parse_quantity(std::string_view text);
std::expected<Price, std::string> parse_price(std::string_view text);

std::string format_money(Money money);
std::string format_signed_money(Money money);
std::string format_quantity(Quantity quantity);
std::string format_price(Price price);
std::string format_percent(Money part, Money whole);

std::string plain_money(Money money);
std::string plain_quantity(Quantity quantity);
std::string plain_price(Price price);

}
