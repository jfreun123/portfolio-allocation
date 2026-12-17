/*
 * An import never stops on something new. An account the data folder has
 * not seen is added to accounts.csv with an unknown tax type, and a symbol
 * it has not seen is added to securities.csv under the Uncategorized
 * category; both are reported so the owner can fill them in afterwards.
 *
 * The operations a front end needs, shared by the command-line tool and the
 * Mac app: compare two snapshots, import a broker export, record an
 * review.
 */
#pragma once

#include "core/date.hpp"
#include "core/money.hpp"
#include "oop/category_scheme.hpp"
#include "oop/diff.hpp"
#include "oop/reconcile.hpp"

#include <cstddef>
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
    std::filesystem::path written;
};

std::optional<Date> previous_snapshot(const std::vector<Date>& dates, Date date);

std::expected<Comparison, std::string> compare(const std::filesystem::path& data_dir,
                                               const oop::CategoryScheme& scheme, Date from, Date to);

std::expected<ImportSummary, std::string> import_file(const std::filesystem::path& data_dir,
                                                      const std::filesystem::path& export_path);

std::expected<void, std::string> add_review(const std::filesystem::path& data_dir, Date snapshot,
                                            const oop::Review& review);

std::string describe(const oop::Change& change);
std::string summarize(const oop::Change& change);
std::string describe_price(const oop::Change& change);

}
