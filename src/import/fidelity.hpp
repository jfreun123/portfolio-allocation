/*
 * Reader for Fidelity's "Portfolio_Positions" CSV export.
 *
 * The file is a header row, one row per position with the account name
 * repeated on each, then disclaimer paragraphs and a final
 * "Date downloaded Dec-16-2026 at ..." line that carries the as-of date.
 */
#pragma once

#include "import/positions.hpp"

#include <expected>
#include <string>
#include <string_view>

namespace portfolio::fidelity {

std::expected<broker::Export, std::string> parse_positions(std::string_view text);

}
