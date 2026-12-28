/*
 * life.csv on disk and what its rows say. read_plan only copies what is in the
 * file; defaults.hpp works out the rest.
 */
#pragma once

#include "app/life/life.hpp"
#include "core/csv.hpp"

namespace portfolio::app {

std::expected<CsvTable, std::string> read_life_file(const std::filesystem::path& path);
std::expected<CsvTable, std::string> read_life(const std::filesystem::path& data_dir);
std::expected<void, std::string> save_life(const std::filesystem::path& data_dir, const CsvTable& table);
std::expected<Life, std::string> read_plan(const CsvTable& table);

}
