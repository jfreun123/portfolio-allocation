/*
 * An import never stops on something new. An account the data folder has
 * not seen is added to accounts.csv with an unknown tax type, and a symbol
 * it has not seen is added to securities.csv under the Uncategorized
 * category; both are reported so the owner can fill them in afterwards.
 *
 * event_totals splits the change between two snapshots by what happened.
 * Money put in or taken out is what was bought, sold and moved as cash;
 * money earned is price movement plus reinvested dividends. Purchases are
 * valued at the later snapshot's price, so any price drift between the
 * purchase and that snapshot is counted as put in, not earned.
 *
 * backup copies the data files (not earlier backups, reference files or
 * reports) into a timestamped folder and keeps the newest backups_to_keep.
 * Every import makes one inside the data directory before changing anything.
 *
 * An import also recognises a ticker change by itself. When a symbol the
 * data folder has never seen arrives in an account, and a holding that was
 * there has gone with exactly the same share count and a similar price, the
 * new symbol is recorded as the old one renamed (securities.csv, formerly)
 * and keeps its label, so it is followed instead of looking like a sale and
 * a purchase. A whole-number share count needs the price within 3%; a
 * fractional one within 15%.
 *
 * The operations a front end needs, shared by the command-line tool and the
 * Mac app: compare two snapshots, import a broker export, record an
 * review.
 */
#pragma once

#include "core/date.hpp"
#include "core/money.hpp"
#include "core/tax_type.hpp"
#include "oop/category_scheme.hpp"
#include "oop/diff.hpp"
#include "oop/reconcile.hpp"

#include <cstddef>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace portfolio::app {

struct Comparison {
    oop::PortfolioDiff changes;
    oop::ReconcileReport report;
};

struct ImportSummary {
    std::string source;
    std::size_t account_count = 0;
    Date as_of;
    Money total;
    bool merged = false;
    std::optional<Date> base_date;
    std::vector<std::string> carried_forward;
    std::vector<std::string> warnings;
    std::vector<std::string> added_accounts;
    std::vector<std::string> added_securities;
    std::vector<std::string> renamed;
    std::filesystem::path written;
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

inline constexpr std::size_t backups_to_keep = 30;

EventTotals event_totals(const Comparison& comparison);

std::expected<std::filesystem::path, std::string> backup(const std::filesystem::path& data_dir,
                                                         const std::filesystem::path& destination,
                                                         std::string_view label);

std::expected<void, std::string> set_category(const std::filesystem::path& data_dir, const std::string& symbol,
                                              const std::string& category);
std::expected<void, std::string> set_tax_type(const std::filesystem::path& data_dir, const std::string& account,
                                              TaxType tax_type);

std::optional<Date> previous_snapshot(const std::vector<Date>& dates, Date date);

std::expected<Comparison, std::string> compare(const std::filesystem::path& data_dir,
                                               const oop::CategoryScheme& scheme, Date from, Date to,
                                               bool with_reviews = true);

Comparison compare_loaded(const oop::Portfolio& before, const oop::Portfolio& after,
                          const std::vector<oop::Rename>& renames, const std::vector<oop::Review>& reviews);

std::expected<ImportSummary, std::string> import_file(const std::filesystem::path& data_dir,
                                                      const std::filesystem::path& export_path);

std::expected<void, std::string> add_review(const std::filesystem::path& data_dir, Date snapshot,
                                            const oop::Review& review);

std::string describe(const oop::Change& change);
std::string summarize(const oop::Change& change);
std::string describe_price(const oop::Change& change);

}
