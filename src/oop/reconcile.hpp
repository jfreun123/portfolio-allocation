/*
 * Reconciliation is a review of everything that differs between two
 * snapshots, one security at a time. A security held in several accounts is
 * one item: its changes are added together into a total, and the changes in
 * each account stay available as parts for display. Each item carries the
 * event the engine suggests for the total (bought, sold, reinvested
 * dividend, price change, cash, other). The owner confirms each one,
 * optionally correcting the event or adding a note; a snapshot is
 * reconciled once every item has been reviewed.
 *
 * Items are ordered by the size of their dollar impact, smallest first, so a
 * review ends on the changes that matter most.
 *
 * Reviews for a snapshot live in reconciliations/YYYY-MM-DD.csv (account,
 * symbol, event, note), named for the later of the two snapshots. Reviews
 * are matched by symbol alone; the account column is kept for older files.
 * A later row for the same symbol replaces an earlier one.
 */
#pragma once

#include "core/csv.hpp"
#include "core/date.hpp"
#include "core/money.hpp"
#include "oop/diff.hpp"

#include <cstddef>
#include <expected>
#include <filesystem>
#include <string>
#include <vector>

namespace portfolio::oop {

struct Review {
    std::string account;
    std::string symbol;
    Event event = Event::Other;
    std::string note;
};

struct ReviewItem {
    std::string symbol;
    Change total;
    std::vector<std::size_t> parts;
    Event suggested = Event::Other;
    Event event = Event::Other;
    bool reviewed = false;
    Money impact;
    std::string note;
};

struct ReconcileReport {
    std::vector<ReviewItem> items;
    std::vector<Review> unmatched;
    std::size_t open_items = 0;
    Money outstanding;

    bool reconciled() const { return open_items == 0 && unmatched.empty(); }
};

ReconcileReport reconcile(const PortfolioDiff& changes, const std::vector<Review>& reviews);

std::expected<std::vector<Review>, std::string> load_reviews(const CsvTable& table);
std::expected<std::vector<Review>, std::string> read_reviews(const std::filesystem::path& data_dir, Date snapshot);

}
