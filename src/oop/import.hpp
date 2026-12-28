/*
 * Turns a broker's positions export into a snapshot.
 *
 * Accounts present in the export are rebuilt from it. Every other account is
 * copied unchanged from the base snapshot and listed in carried_forward. The
 * base is the snapshot already saved for the export's date when there is
 * one, so a second broker's export merges into the first; otherwise it is
 * the most recent earlier snapshot.
 *
 * An export's account label is matched against the account column of
 * accounts.csv, or against its optional import_name column when the broker
 * uses a different label; import_name may hold several labels separated by
 * a vertical bar. Categories and notes come from securities.csv
 * (symbol, category, note); the import refuses to proceed until every symbol
 * in the export has a row there. Cash is the symbol CASH. The optional
 * formerly column records a ticker's previous symbol, and the optional
 * import_symbol column lists other symbols a source uses for the same
 * security, separated by a vertical bar; those are stored under symbol.
 *
 * Warnings flag places where shares times price disagrees with the market
 * value or account total the broker reported.
 *
 * read_securities is empty when there is no securities.csv yet.
 */
#pragma once

#include "core/csv.hpp"
#include "import/positions.hpp"
#include "oop/category_scheme.hpp"
#include "oop/diff.hpp"
#include "oop/portfolio.hpp"

#include <expected>
#include <filesystem>
#include <string>
#include <vector>

namespace portfolio::oop {

struct SecurityInfo {
    std::string symbol;
    std::string category;
    std::string note;
    std::string formerly;
    std::string import_symbol;
};

struct ImportOutcome {
    Portfolio portfolio;
    std::vector<std::string> warnings;
    std::vector<std::string> carried_forward;
};

std::expected<std::vector<SecurityInfo>, std::string> load_securities(const CsvTable& table);
std::expected<std::vector<SecurityInfo>, std::string> read_securities(const std::filesystem::path& data_dir);

std::expected<ImportOutcome, std::string> import_positions(const broker::Export& exported, const CsvTable& accounts,
                                                           const std::vector<SecurityInfo>& securities,
                                                           const CategoryScheme& scheme, const Portfolio* base);

std::string resolve_account(const CsvTable& accounts, const std::string& label);
const SecurityInfo* find_security(const std::vector<SecurityInfo>& securities, std::string_view symbol);

std::string to_holdings_csv(const Portfolio& portfolio);

std::vector<Rename> renames_from(const std::vector<SecurityInfo>& securities);

}
