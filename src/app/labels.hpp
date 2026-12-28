/*
 * The label of a security and the tax type of an account, as the owner sets them.
 *
 * set_category adds the label to categories.csv, and the symbol to securities.csv,
 * when they are not there yet.
 */
#pragma once

#include "core/tax_type.hpp"

#include <expected>
#include <filesystem>
#include <string>

namespace portfolio::app {

std::expected<void, std::string> set_category(const std::filesystem::path& data_dir, const std::string& symbol,
                                              const std::string& category);
std::expected<void, std::string> set_tax_type(const std::filesystem::path& data_dir, const std::string& account,
                                              TaxType tax_type);

}
