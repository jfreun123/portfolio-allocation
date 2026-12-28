/*
 * What changed between two snapshots, in numbers and in words.
 *
 * event_totals splits the change between two snapshots by what happened.
 * Money put in or taken out is what was bought, sold and moved as cash;
 * money earned is price movement plus reinvested dividends. Purchases are
 * valued at the later snapshot's price, so any price drift between the
 * purchase and that snapshot is counted as put in, not earned.
 */
#pragma once

#include "core/date.hpp"
#include "core/money.hpp"
#include "oop/category_scheme.hpp"
#include "oop/diff.hpp"
#include "oop/reconcile.hpp"

#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace portfolio::app {

struct Comparison {
    oop::PortfolioDiff changes;
    oop::ReconcileReport report;
};

struct EventTotals {
    Money bought;
    Money sold;
    Money dividends;
    Money price;
    Money cash;
    Money other;

    Money contributed() const { return bought + sold + cash; }
    Money earned() const { return price + dividends; }
};

EventTotals event_totals(const Comparison& comparison);
std::optional<Date> previous_snapshot(const std::vector<Date>& dates, Date date);
std::expected<Comparison, std::string> compare(const std::filesystem::path& data_dir,
                                               const oop::CategoryScheme& scheme, Date from, Date to,
                                               bool with_reviews = true);
Comparison compare_loaded(const oop::Portfolio& before, const oop::Portfolio& after,
                          const std::vector<oop::Rename>& renames, const std::vector<oop::Review>& reviews);

std::string describe(const oop::Change& change);
std::string summarize(const oop::Change& change);
std::string describe_price(const oop::Change& change);

}
