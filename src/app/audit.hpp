/*
 * Accuracy checks.
 *
 * audit runs every check that can be made from the data folder alone and
 * reports each as a pass, a warning (worth a look, not wrong) or a failure:
 *   - totals add up the same way along every dimension
 *   - the object-oriented and data-oriented engines, written separately,
 *     agree on every total, rollup and change
 *   - the changes between two snapshots add up to the difference in value
 *   - each account matches the total its broker reported at import time
 *   - every account was refreshed, nothing is uncategorized, no tax type is
 *     unknown, and nothing moved by an implausible amount
 *   - when a transaction history has been fetched, it reproduces the share
 *     counts and cash of every earlier snapshot
 *
 * Where each account's data came from, when, and the total the broker
 * reported are recorded per snapshot in sources/YYYY-MM-DD.csv (account,
 * source, reported_total, as_of) when a snapshot is imported.
 *
 * verify_against compares a stored snapshot with a broker export obtained
 * some other way, position by position. Share counts must match exactly;
 * prices and cash are compared loosely because the two were read at
 * different moments.
 */
#pragma once

#include "core/date.hpp"
#include "core/money.hpp"
#include "oop/category_scheme.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace portfolio::app {

enum class Verdict { Pass, Warn, Fail };

std::string_view to_string(Verdict verdict);

struct Check {
    std::string name;
    Verdict verdict = Verdict::Pass;
    std::string detail;
};

struct AuditReport {
    std::vector<Check> checks;
    std::size_t failed = 0;
    std::size_t warned = 0;

    bool passed() const { return failed == 0; }
};

struct SourceRow {
    std::string account;
    std::string source;
    std::optional<Money> reported_total;
    std::string as_of;
};

struct Mismatch {
    std::string account;
    std::string symbol;
    std::string what;
    std::string in_snapshot;
    std::string in_file;
};

struct Verification {
    std::string source;
    Date file_date;
    Date snapshot_date;
    std::size_t positions_checked = 0;
    std::vector<Mismatch> mismatches;
};

std::int64_t allowed_gap_cents(std::size_t holdings, Money total);

std::vector<SourceRow> read_sources(const std::filesystem::path& data_dir, Date snapshot);
std::expected<void, std::string> write_sources(const std::filesystem::path& data_dir, Date snapshot,
                                               const std::vector<SourceRow>& rows);

std::expected<AuditReport, std::string> audit(const std::filesystem::path& data_dir,
                                              const oop::CategoryScheme& scheme, const std::vector<Date>& dates,
                                              Date date);

std::expected<Verification, std::string> verify_against(const std::filesystem::path& data_dir,
                                                        const std::filesystem::path& export_path);

}
