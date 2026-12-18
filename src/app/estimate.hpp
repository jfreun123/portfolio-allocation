/*
 * Estimated weekly snapshots for the gaps between real ones.
 *
 * Inputs, both written by a front end into the data directory:
 *   history/transactions.csv   date, account, symbol, type, units, amount
 *   history/prices.csv         symbol, date, price
 *
 * For every Friday from a start date to the latest real snapshot, holdings
 * are rebuilt by starting from the latest real snapshot and undoing each
 * transaction after that Friday: its units come back off the
 * share count and its amount comes back off the account's cash (for accounts
 * that hold cash at all). Units and amounts are taken with the signs the
 * source reports. A symbol that has since been renamed is carried under its
 * current name. Each position is priced at the latest public price on or
 * before the Friday; failing that at the price implied by the owner's own
 * nearest transaction in it (amount divided by units, ignoring transactions
 * of under a fifth of a share, whose rounding makes the quotient unreliable); failing that by a
 * straight line between the prices in the real snapshots either side. Results go to estimates/YYYY-MM-DD.csv, in the same
 * format as real snapshots but never mixed with them: reviews and accuracy
 * checks only ever see real snapshots.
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
 * As a check on the transaction history, each earlier real snapshot is also
 * rebuilt the same way; any share count or cash balance that does not come
 * back to what was actually held is reported as a mismatch. Holdings a
 * snapshot records only by value are not compared.
 */
#pragma once

#include "core/date.hpp"

#include <cstddef>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace portfolio::app {

struct ShareMismatch {
    std::string date;
    std::string account;
    std::string symbol;
    std::string held;
    std::string rebuilt;
};

struct EstimateResult {
    std::size_t weeks = 0;
    std::string first;
    std::string last;
    std::size_t transactions = 0;
    std::vector<std::string> notes;
    std::vector<ShareMismatch> mismatches;
};

struct HistoryCheck {
    std::size_t transactions = 0;
    std::size_t snapshots_checked = 0;
    std::vector<ShareMismatch> mismatches;
};

bool has_history(const std::filesystem::path& data_dir);
std::expected<HistoryCheck, std::string> check_history(const std::filesystem::path& data_dir);
std::expected<EstimateResult, std::string> build_estimates(const std::filesystem::path& data_dir, Date start);

}
