#include "app/comparison.hpp"

#include "oop/import.hpp"
#include "oop/loader.hpp"

#include <format>

namespace portfolio::app {

namespace {

std::string describe_numbers(const oop::Change& change) {
    if (change.kind == oop::ChangeKind::SharesChanged) {
        return std::format("{} -> {} shares", format_quantity(*change.old_shares),
                           format_quantity(*change.new_shares));
    }
    if (change.kind == oop::ChangeKind::PriceChanged) {
        return std::format("{} -> {}", format_price(*change.old_price), format_price(*change.new_price));
    }
    if (change.kind == oop::ChangeKind::Added && change.new_shares) {
        return std::format("{} shares", format_quantity(*change.new_shares));
    }
    if (change.kind == oop::ChangeKind::Removed && change.old_shares) {
        return std::format("{} shares", format_quantity(*change.old_shares));
    }
    return std::format("{} -> {}", format_money(change.old_value), format_money(change.new_value));
}

}

EventTotals event_totals(const Comparison& comparison) {
    EventTotals totals;
    totals.price = comparison.changes.market_total;
    for (const oop::ReviewItem& item : comparison.report.items) {
        const Money moved = item.total.activity_effect + item.total.unattributed_effect;
        switch (item.event) {
        case oop::Event::Bought:
            totals.bought += moved;
            break;
        case oop::Event::Sold:
            totals.sold += moved;
            break;
        case oop::Event::ReinvestedDividend:
            totals.dividends += moved;
            break;
        case oop::Event::PriceChange:
            totals.price += moved;
            break;
        case oop::Event::CashMoved:
            totals.cash += moved;
            break;
        case oop::Event::Other:
            totals.other += moved;
            break;
        }
    }
    return totals;
}

std::optional<Date> previous_snapshot(const std::vector<Date>& dates, Date date) {
    std::optional<Date> previous;
    for (Date candidate : dates) {
        if (candidate < date) {
            previous = candidate;
        }
    }
    return previous;
}

std::expected<Comparison, std::string> compare(const std::filesystem::path& data_dir,
                                               const oop::CategoryScheme& scheme, Date from, Date to,
                                               bool with_reviews) {
    const auto before = oop::read_snapshot(data_dir, scheme, from);
    if (!before) {
        return std::unexpected(before.error());
    }
    const auto after = oop::read_snapshot(data_dir, scheme, to);
    if (!after) {
        return std::unexpected(after.error());
    }
    auto reviews = oop::read_reviews(data_dir, to);
    if (!reviews) {
        return std::unexpected(reviews.error());
    }
    if (!with_reviews) {
        reviews->clear();
    }
    const auto securities = oop::read_securities(data_dir);
    if (!securities) {
        return std::unexpected(securities.error());
    }
    return compare_loaded(*before, *after, oop::renames_from(*securities), *reviews);
}

Comparison compare_loaded(const oop::Portfolio& before, const oop::Portfolio& after,
                          const std::vector<oop::Rename>& renames, const std::vector<oop::Review>& reviews) {
    Comparison comparison;
    comparison.changes = oop::diff(before, after, renames);
    comparison.report = oop::reconcile(comparison.changes, reviews);
    return comparison;
}

std::string summarize(const oop::Change& change) {
    const std::string renamed = change.old_symbol.empty() ? "" : std::format(" (was {})", change.old_symbol);
    switch (change.kind) {
    case oop::ChangeKind::Added:
        if (change.new_shares) {
            return std::format("Bought {} shares, a new position", format_quantity(*change.new_shares));
        }
        return "New holding";
    case oop::ChangeKind::Removed:
        if (change.old_shares) {
            return std::format("Sold all {} shares", format_quantity(*change.old_shares));
        }
        return "Holding closed";
    case oop::ChangeKind::SharesChanged: {
        const std::int64_t before = change.old_shares->ten_thousandths;
        const std::int64_t after = change.new_shares->ten_thousandths;
        const Quantity moved{after > before ? after - before : before - after};
        const std::string_view direction = after > before ? "more" : "fewer";
        return std::format("{} {} shares: {} to {}{}", format_quantity(moved), direction,
                           format_quantity(*change.old_shares), format_quantity(*change.new_shares), renamed);
    }
    case oop::ChangeKind::PriceChanged:
        return describe_price(change) + renamed;
    case oop::ChangeKind::ValueChanged:
        return std::format("{} to {}", format_money(change.old_value), format_money(change.new_value));
    }
    return "";
}

std::string describe_price(const oop::Change& change) {
    if (!change.old_price || !change.new_price || !change.old_shares) {
        return "";
    }
    return std::format("{} to {} a share", format_price(*change.old_price), format_price(*change.new_price));
}

std::string describe(const oop::Change& change) {
    if (change.old_symbol.empty()) {
        return describe_numbers(change);
    }
    return std::format("was {}; {}", change.old_symbol, describe_numbers(change));
}

}
