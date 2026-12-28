/*
 * One snapshot and how it differs from an earlier one, as JSON for the front end.
 *
 * read_overview finds the snapshot for date, the latest when empty, and compares it
 * with the one before it unless earlier names another. usual_earlier is that one
 * before. Reviews belong to the usual pair, so only that one is_reviewable.
 */
#pragma once

#include "app/audit.hpp"
#include "app/comparison.hpp"
#include "app/import_file.hpp"
#include "app/verify.hpp"
#include "core/date.hpp"
#include "oop/category_scheme.hpp"
#include "oop/portfolio.hpp"

#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace portfolio::capi {

struct Overview {
    std::vector<Date> dates;
    Date date;
    oop::CategoryScheme scheme;
    oop::Portfolio portfolio;
    std::optional<Date> usual_earlier;
    std::optional<oop::Portfolio> earlier;
    std::optional<app::Comparison> comparison;
    bool is_reviewable = false;
    app::AuditReport audit;
};

std::expected<Overview, std::string> read_overview(const std::filesystem::path& data_dir, std::optional<Date> date, std::optional<Date> earlier);
std::string overview_json(const Overview& overview);
std::string verification_json(const app::Verification& result);
std::string import_json(const app::ImportSummary& summary);

}
