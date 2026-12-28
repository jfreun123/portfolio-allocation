#include "app/life/today.hpp"

#include "app/transactions.hpp"
#include "app/profile.hpp"
#include "app/years.hpp"
#include "oop/allocation.hpp"
#include "oop/loader.hpp"

#include <algorithm>
#include <chrono>

namespace portfolio::app {

namespace {

constexpr std::chrono::days a_year{365};
constexpr std::chrono::days about_a_year{330};

bool is_for_retirement(const oop::Account& account) {
    return account.tax_type() == TaxType::Roth || account.tax_type() == TaxType::Traditional;
}

Money retirement_in(const oop::Portfolio& portfolio) {
    Money total;
    for (const oop::Account& account : portfolio.accounts()) {
        total += is_for_retirement(account) ? account.value() : Money{};
    }
    return total;
}

double stocks_in(const oop::Portfolio& portfolio, const oop::CategoryScheme& scheme) {
    if (portfolio.value().cents <= 0) {
        return 1.0;
    }
    for (const oop::Slice& slice : oop::by_asset_class(portfolio, scheme)) {
        if (slice.label == "Equities") {
            return static_cast<double>(slice.value.cents) / static_cast<double>(portfolio.value().cents);
        }
    }
    return 1.0;
}

Money contributed_over_a_year(const MoneyHistory& money, const oop::Portfolio& portfolio, Date until) {
    const auto last = std::chrono::sys_days{until};
    if (!money.first || last - std::chrono::sys_days{*money.first} < about_a_year) {
        return {};
    }
    Money total;
    for (const MoneyMove& move : money.moves) {
        const oop::Account* account = portfolio.find_account(move.account);
        const auto days_ago = last - std::chrono::sys_days{move.date};
        const bool is_recent = days_ago >= std::chrono::days{0} && days_ago < a_year;
        if (account != nullptr && is_for_retirement(*account) && move.kind == MoveKind::Deposit && is_recent) {
            total += move.amount;
        }
    }
    return std::max(total, Money{});
}

}

std::expected<Today, std::string> read_today(const std::filesystem::path& data_dir) {
    Today today;
    const auto review = years(data_dir, "");
    if (!review) {
        return std::unexpected(review.error());
    }
    if (!review->rows.empty()) {
        today.holdings.net_worth = Money{review->rows.back().net_worth.shown().value_or(0)};
    }
    const auto birth = birth_date(data_dir);
    if (!birth) {
        return std::unexpected(birth.error());
    }
    today.birth = *birth;
    const auto dates = oop::list_snapshots(data_dir);
    if (!dates || dates->empty()) {
        return today;
    }
    const Date latest_date = dates->back();
    if (today.birth) {
        today.age = age_on(*today.birth, latest_date);
    }
    const auto scheme = oop::read_categories(data_dir);
    if (!scheme) {
        return std::unexpected(scheme.error());
    }
    const auto latest = oop::read_snapshot(data_dir, *scheme, latest_date);
    if (!latest) {
        return std::unexpected(latest.error());
    }
    today.holdings.retirement = retirement_in(*latest);
    today.holdings.stocks = stocks_in(*latest, *scheme);
    if (has_history(data_dir)) {
        const auto money = money_history(data_dir);
        if (!money) {
            return std::unexpected(money.error());
        }
        today.holdings.contributed = contributed_over_a_year(*money, *latest, latest_date);
    }
    return today;
}

}
