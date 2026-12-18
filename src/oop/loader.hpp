/*
 * Builds a Portfolio from CSV tables and rejects anything inconsistent:
 * unknown accounts or categories, duplicate holdings, and rows that are
 * neither a clean shares-and-price position nor a clean value-only holding.
 * The cost_basis column is optional.
 *
 * When the data directory has a securities.csv, the label it gives a symbol
 * replaces the one stored in the snapshot, so relabelling a security applies
 * to every snapshot at once.
 *
 * A data directory holds categories.csv, accounts.csv and
 * snapshots/YYYY-MM-DD.csv, one holdings file per snapshot date. Estimated
 * snapshots use the same format in a folder of their own, named when
 * listing or reading; a folder that does not exist lists as empty.
 */
#pragma once

#include "core/csv.hpp"
#include "core/date.hpp"
#include "oop/category_scheme.hpp"
#include "oop/portfolio.hpp"

#include <expected>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace portfolio::oop {

std::expected<CategoryScheme, std::string> load_categories(const CsvTable& categories);
std::expected<Portfolio, std::string> load_portfolio(const CsvTable& accounts, const CsvTable& holdings,
                                                     const CategoryScheme& scheme, Date as_of);

std::expected<CategoryScheme, std::string> read_categories(const std::filesystem::path& data_dir);
std::expected<std::vector<Date>, std::string> list_snapshots(const std::filesystem::path& data_dir,
                                                             std::string_view folder = "snapshots");
std::expected<Portfolio, std::string> read_snapshot(const std::filesystem::path& data_dir,
                                                    const CategoryScheme& scheme, Date as_of,
                                                    std::string_view folder = "snapshots");

}
