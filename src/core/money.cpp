#include "core/money.hpp"

#include <format>

namespace portfolio {

namespace {

std::expected<std::int64_t, std::string> parse_fixed(std::string_view text, int decimals) {
    bool negative = false;
    bool seen_digit = false;
    bool seen_point = false;
    bool rounding_decided = false;
    bool round_up = false;
    int fraction_digits = 0;
    std::int64_t raw = 0;

    for (char c : text) {
        if (c == '$' || c == ',' || c == ' ') {
            continue;
        }
        if (c == '-' && !negative && !seen_digit && !seen_point) {
            negative = true;
            continue;
        }
        if (c == '.' && !seen_point) {
            seen_point = true;
            continue;
        }
        if (c < '0' || c > '9') {
            return std::unexpected(std::format("'{}' is not a number", text));
        }
        seen_digit = true;
        const int digit = c - '0';
        if (!seen_point || fraction_digits < decimals) {
            raw = raw * 10 + digit;
            if (seen_point) {
                ++fraction_digits;
            }
        } else if (!rounding_decided) {
            round_up = digit >= 5;
            rounding_decided = true;
        }
    }

    if (!seen_digit) {
        return std::unexpected(std::format("'{}' is not a number", text));
    }
    while (fraction_digits < decimals) {
        raw *= 10;
        ++fraction_digits;
    }
    if (round_up) {
        ++raw;
    }
    return negative ? -raw : raw;
}

std::string group_thousands(std::int64_t whole) {
    const std::string digits = std::to_string(whole);
    std::string grouped;
    for (std::size_t i = 0; i < digits.size(); ++i) {
        if (i > 0 && (digits.size() - i) % 3 == 0) {
            grouped += ',';
        }
        grouped += digits[i];
    }
    return grouped;
}

}

std::expected<Money, std::string> parse_money(std::string_view text) {
    const auto raw = parse_fixed(text, 2);
    if (!raw) {
        return std::unexpected(raw.error());
    }
    return Money{*raw};
}

std::expected<Quantity, std::string> parse_quantity(std::string_view text) {
    const auto raw = parse_fixed(text, 4);
    if (!raw) {
        return std::unexpected(raw.error());
    }
    return Quantity{*raw};
}

std::expected<Price, std::string> parse_price(std::string_view text) {
    const auto raw = parse_fixed(text, 4);
    if (!raw) {
        return std::unexpected(raw.error());
    }
    return Price{*raw};
}

std::string format_money(Money money) {
    const bool negative = money.cents < 0;
    const std::int64_t cents = negative ? -money.cents : money.cents;
    return std::format("{}${}.{:02}", negative ? "-" : "", group_thousands(cents / 100), cents % 100);
}

std::string format_signed_money(Money money) {
    if (money.cents > 0) {
        return "+" + format_money(money);
    }
    return format_money(money);
}

std::string format_quantity(Quantity quantity) {
    const bool negative = quantity.ten_thousandths < 0;
    const std::int64_t raw = negative ? -quantity.ten_thousandths : quantity.ten_thousandths;
    return std::format("{}{}.{:04}", negative ? "-" : "", group_thousands(raw / 10'000), raw % 10'000);
}

std::string format_price(Price price) {
    const std::int64_t raw = price.ten_thousandths;
    if (raw % 100 == 0) {
        return std::format("${}.{:02}", group_thousands(raw / 10'000), raw % 10'000 / 100);
    }
    return std::format("${}.{:04}", group_thousands(raw / 10'000), raw % 10'000);
}

std::string plain_money(Money money) {
    const bool negative = money.cents < 0;
    const std::int64_t cents = negative ? -money.cents : money.cents;
    return std::format("{}{}.{:02}", negative ? "-" : "", cents / 100, cents % 100);
}

std::string plain_quantity(Quantity quantity) {
    const bool negative = quantity.ten_thousandths < 0;
    const std::int64_t raw = negative ? -quantity.ten_thousandths : quantity.ten_thousandths;
    return std::format("{}{}.{:04}", negative ? "-" : "", raw / 10'000, raw % 10'000);
}

std::string plain_price(Price price) {
    return std::format("{}.{:04}", price.ten_thousandths / 10'000, price.ten_thousandths % 10'000);
}

std::string format_percent(Money part, Money whole) {
    if (whole.cents == 0) {
        return "0.0%";
    }
    const double ratio = 100.0 * part.cents / whole.cents;
    return std::format("{:.1f}%", ratio);
}

}
