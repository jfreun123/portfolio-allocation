/*
 * What the owner says a change between two snapshots was, one row a change in
 * reconciliations/YYYY-MM-DD.csv.
 */
#pragma once

#include "core/date.hpp"
#include "oop/reconcile.hpp"

#include <expected>
#include <filesystem>
#include <string>

namespace portfolio::app {

std::expected<void, std::string> add_review(const std::filesystem::path& data_dir, Date snapshot,
                                            const oop::Review& review);

}
