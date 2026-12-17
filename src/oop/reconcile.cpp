#include "oop/reconcile.hpp"

#include <algorithm>
#include <format>

namespace portfolio::oop {

namespace {

Money magnitude(Money money) {
    return money < Money{} ? Money{} - money : money;
}

bool smaller_impact(const ReviewItem& a, const ReviewItem& b) {
    return magnitude(a.impact) < magnitude(b.impact);
}

ReviewItem* find_item(std::vector<ReviewItem>& items, const Review& review) {
    for (ReviewItem& item : items) {
        if (item.account == review.account && item.symbol == review.symbol) {
            return &item;
        }
    }
    return nullptr;
}

}

ReconcileReport reconcile(const PortfolioDiff& changes, const std::vector<Review>& reviews) {
    ReconcileReport report;
    for (std::size_t i = 0; i < changes.changes.size(); ++i) {
        const Change& change = changes.changes[i];
        ReviewItem item;
        item.change_index = i;
        item.account = change.account;
        item.symbol = change.symbol;
        item.suggested = classify(change);
        item.event = item.suggested;
        item.impact = change.new_value - change.old_value;
        report.items.push_back(item);
    }

    for (const Review& review : reviews) {
        ReviewItem* item = find_item(report.items, review);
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
