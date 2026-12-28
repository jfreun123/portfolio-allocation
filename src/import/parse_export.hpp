/*
 * Reads any export this program knows. The first line of the file says which
 * broker's reader to use.
 */
#pragma once

#include "import/positions.hpp"

#include <expected>
#include <string>
#include <string_view>

namespace portfolio::broker {

std::expected<Export, std::string> parse_export(std::string_view text);

}
