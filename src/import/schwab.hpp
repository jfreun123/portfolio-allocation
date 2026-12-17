/*
 * Reader for Schwab's "All-Accounts-Positions" CSV export.
 *
 * The file is a title line carrying the as-of date, then one block per
 * account: a line with the account label, a header row, one row per
 * position, a "Cash & Cash Investments" row and a "Positions Total" row.
 * Account labels such as "Roth_Contributory_IRA ...123" are cleaned to
 * "Roth Contributory IRA". Columns are located by name, so extra or
 * reordered columns in the export are fine.
 */
#pragma once

#include "import/positions.hpp"

#include <expected>
#include <string>
#include <string_view>

namespace portfolio::schwab {

std::expected<broker::Export, std::string> parse_positions(std::string_view text);

}
