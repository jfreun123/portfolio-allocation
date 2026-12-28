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

std::int64_t allowed_gap_cents(std::size_t holdings, Money total);

std::expected<AuditReport, std::string> audit(const std::filesystem::path& data_dir,
                                              const oop::CategoryScheme& scheme, const std::vector<Date>& dates,
                                              Date date);

}
