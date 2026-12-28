/*
 * How an account is taxed: taxable, Roth, traditional, or not known yet.
 */
#pragma once

#include <cstddef>
#include <expected>
#include <string>
#include <string_view>

namespace portfolio {

enum class TaxType { Taxable, Roth, Traditional, Unknown };

inline constexpr std::size_t tax_type_count = 4;

std::expected<TaxType, std::string> parse_tax_type(std::string_view text);
std::string_view to_string(TaxType tax_type);

}
