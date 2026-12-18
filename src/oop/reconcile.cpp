#include "oop/reconcile.hpp"

#include <algorithm>
#include <cstdint>
#include <string_view>
#include <format>

namespace portfolio::oop {

namespace {

Money magnitude(Money money) {
    return money < Money{} ? Money{} - money : money;
}

bool smaller_impact(const ReviewItem& a, const ReviewItem& b) {
    return magnitude(a.impact) < magnitude(b.impact);
}

ReviewItem* find_item(std::vector<ReviewItem>& items, std::string_view symbol) {
    for (ReviewItem& item : items) {
        if (item.symbol == symbol) {
            return &item;
        }
    }
    return nullptr;
}

Change combine(const PortfolioDiff& changes, const std::vector<std::size_t>& parts) {
    Change total;
    std::int64_t old_units = 0;
    std::int64_t new_units = 0;
    bool has_old_shares = false;
    bool has_new_shares = false;
    bool has_value_only = false;

    for (std::size_t index : parts) {
        const Change& part = changes.changes[index];
        total.symbol = part.symbol;
        if (!part.old_symbol.empty()) {
            total.old_symbol = part.old_symbol;
        }
        total.old_value += part.old_value;
        total.new_value += part.new_value;
        total.market_effect += part.market_effect;
        total.activity_effect += part.activity_effect;
        total.unattributed_effect += part.unattributed_effect;
        if (part.old_shares) {
            old_units += part.old_shares->ten_thousandths;
            has_old_shares = true;
        }
        if (part.new_shares) {
            new_units += part.new_shares->ten_thousandths;
            has_new_shares = true;
        }
        if (part.kind == ChangeKind::ValueChanged) {
            has_value_only = true;
        }
        if (part.old_price && !total.old_price) {
            total.old_price = part.old_price;
        }
        if (part.new_price && !total.new_price) {
            total.new_price = part.new_price;
        }
    }
    if (parts.size() == 1) {
        total.account = changes.changes[parts.front()].account;
    }

    if (has_value_only) {
        total.kind = ChangeKind::ValueChanged;
        total.old_price.reset();
        total.new_price.reset();
        return total;
    }
    if (has_old_shares) {
        total.old_shares = Quantity{old_units};
    }
    if (has_new_shares) {
        total.new_shares = Quantity{new_units};
    }
    if (!has_old_shares) {
        total.kind = ChangeKind::Added;
    } else if (!has_new_shares) {
        total.kind = ChangeKind::Removed;
    } else {
        total.kind = old_units == new_units ? ChangeKind::PriceChanged : ChangeKind::SharesChanged;
    }
    return total;
}

}

ReconcileReport reconcile(const PortfolioDiff& changes, const std::vector<Review>& reviews) {
    ReconcileReport report;
    for (std::size_t i = 0; i < changes.changes.size(); ++i) {
        const std::string& symbol = changes.changes[i].symbol;
        ReviewItem* item = find_item(report.items, symbol);
        if (item == nullptr) {
            report.items.push_back(ReviewItem{});
            item = &report.items.back();
            item->symbol = symbol;
        }
        item->parts.push_back(i);
    }
    for (ReviewItem& item : report.items) {
        item.total = combine(changes, item.parts);
        item.suggested = classify(item.total);
        item.event = item.suggested;
        item.impact = item.total.new_value - item.total.old_value;
    }

    for (const Review& review : reviews) {
        ReviewItem* item = find_item(report.items, review.symbol);
        if (item == nullptr) {
            report.unmatched.push_back(review);
            continue;
        }
        item->event = review.event;
        item->note = review.note;
        item->reviewed = true;
    }

    std::stable_sort(report.items.begin(), report.items.end(), smaller_impact);

    for (const ReviewItem& item : report.items) {
        if (!item.reviewed) {
            ++report.open_items;
            report.outstanding += magnitude(item.impact);
        }
    }
    return report;
}

std::expected<std::vector<Review>, std::string> load_reviews(const CsvTable& table) {
    const auto columns = table.columns({"account", "symbol", "event", "note"});
    if (!columns) {
        return std::unexpected("reconciliation: " + columns.error());
    }
    const std::vector<std::size_t>& c = *columns;

    std::vector<Review> reviews;
    for (std::size_t row = 0; row < table.rows.size(); ++row) {
        const std::vector<std::string>& cells = table.rows[row];
        const auto event = parse_event(cells[c[2]]);
        if (!event) {
            return std::unexpected(std::format("reconciliation line {}: {}", row + 2, event.error()));
        }
        reviews.push_back(Review{cells[c[0]], cells[c[1]], *event, cells[c[3]]});
    }
    return reviews;
}

std::expected<std::vector<Review>, std::string> read_reviews(const std::filesystem::path& data_dir, Date snapshot) {
    const std::filesystem::path path = data_dir / "reconciliations" / (format_date(snapshot) + ".csv");
    if (!std::filesystem::exists(path)) {
        return std::vector<Review>{};
    }
    const auto table = read_csv(path);
    if (!table) {
        return std::unexpected(table.error());
    }
    return load_reviews(*table);
}

}
