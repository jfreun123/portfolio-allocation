/*
 * Minimal CSV reader: quoted fields, doubled-quote escapes, CRLF or LF line
 * endings. parse_csv_records returns the raw rows; parse_csv treats the first
 * row as a header and requires every other row to match its width.
 *
 * append_row adds one row to a file whose header is already known, leaving empty any
 * column that fields does not name.
 */
#pragma once

#include <cstddef>
#include <expected>
#include <filesystem>
#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace portfolio {

using CsvFields = std::vector<std::pair<std::string_view, std::string>>;

struct CsvTable {
    std::vector<std::string> header;
    std::vector<std::vector<std::string>> rows;

    std::expected<std::size_t, std::string> column(std::string_view name) const;
    std::expected<std::vector<std::size_t>, std::string> columns(std::initializer_list<std::string_view> names) const;
};

std::expected<std::vector<std::vector<std::string>>, std::string> parse_csv_records(std::string_view text);
std::expected<CsvTable, std::string> parse_csv(std::string_view text);
std::expected<std::string, std::string> read_text(const std::filesystem::path& path);
std::string csv_field(std::string_view text);
std::expected<CsvTable, std::string> read_csv(const std::filesystem::path& path);
std::expected<void, std::string> write_csv(const std::filesystem::path& path, const CsvTable& table);
bool has_value(const CsvTable& table, std::size_t column, std::string_view value);
std::expected<void, std::string> append_row(const std::filesystem::path& path, const CsvTable& table, const CsvFields& fields);

}
