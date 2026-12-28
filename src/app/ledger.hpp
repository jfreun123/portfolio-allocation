/*
 * The transactions and every real snapshot, read together and made to agree.
 *
 * A symbol that has since been renamed is carried under its
 * current name. Each position is priced at the latest public price on or
 * before the Friday; failing that at the price implied by the owner's own
 * nearest transaction in it (amount divided by units, ignoring transactions
 * of under a fifth of a share, whose rounding makes the quotient unreliable); failing that by a
 * straight line between the prices in the real snapshots either side.
 *
 * Three things that brokers do are recognised without any setup:
 *   - A code in the transactions that is not a held symbol (retirement plans
 *     report funds under internal codes) is matched to the one holding in
 *     that account whose price it always traded at and whose share count its
 *     units add up to. The match is saved to securities.csv as an
 *     import_symbol so later imports know it too.
 *   - A fund exchanged into another on the same day for the same amount (a
 *     plan changing its line-up) takes its successor's label.
 *   - A symbol that only ever trades at exactly $1.00 a unit and is not a
 *     holding (a cash sweep) is treated as cash.
 * Each is reported in the result's notes.
 *
 * read_ledger only reads. learned_codes holds the codes it matched, for a caller that
 * wants to save them. covered_from is the first day the history reaches: estimates
 * begin on the first Friday of it, so up to six days before the first of them.
 */
#pragma once

#include "app/transactions.hpp"
#include "core/csv.hpp"
#include "core/date.hpp"
#include "core/money.hpp"
#include "oop/category_scheme.hpp"
#include "oop/import.hpp"
#include "oop/portfolio.hpp"

#include <cstdint>
#include <expected>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace portfolio::app {

inline constexpr std::int64_t share_tolerance = 5;

struct PricePoint {
    Date date;
    Price price;
};

using Key = std::pair<std::string, std::string>;
using PriceTable = std::map<std::string, std::vector<PricePoint>>;

struct Ledger {
    std::filesystem::path data_dir;
    CsvTable accounts;
    Date covered_from;
    oop::CategoryScheme scheme;
    std::vector<Date> real_dates;
    std::vector<oop::Portfolio> real;
    std::vector<oop::SecurityInfo> securities;
    std::vector<Transaction> transactions;
    PriceTable published;
    PriceTable implied;
    std::map<std::string, std::string> successors;
    std::map<std::string, std::string> learned_codes;
    std::vector<std::string> cash_accounts;
    std::vector<std::string> covered_accounts;
    std::vector<std::string> notes;
};

std::expected<Ledger, std::string> read_ledger(const std::filesystem::path& data_dir);
std::optional<Price> price_at(const Ledger& ledger, const std::string& symbol, Date target);
std::optional<Price> nearest(const PriceTable& table, const std::string& symbol, Date target, int allowed_days);
std::string category_of(const Ledger& ledger, std::string symbol);
std::string name_of(const Ledger& ledger, const std::string& symbol, const std::string& fallback);
std::string current_symbol(const std::vector<oop::SecurityInfo>& securities, const std::string& symbol);

}
