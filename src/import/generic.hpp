/*
 * Reader for the neutral positions format, the one every other source can
 * be converted to. It is a plain CSV with the columns
 *
 *   date, account, symbol, description, shares, price, value, cost_basis
 *
 * Give shares and price for a position, or value alone for cash and
 * anything known only by its dollar amount; cost_basis is optional, and so
 * are a broker column naming where the account is held and an account_total
 * column giving the whole-account value the source reported, which the
 * import checks the positions against. The symbol CASH marks
 * cash. Every row carries the same YYYY-MM-DD date.
 *
 * A connector for a new broker, an API client or a hand-kept sheet only has
 * to produce this file; the rest of the import is shared.
 */
#pragma once

#include "import/positions.hpp"

#include <expected>
#include <string>
#include <string_view>

namespace portfolio::generic {

inline constexpr std::string_view header_prefix = "date,account,";

std::expected<broker::Export, std::string> parse_positions(std::string_view text);

}
