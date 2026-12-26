#include "app/history.hpp"

#include "core/csv.hpp"

#include <algorithm>
#include <format>
#include <map>
#include <set>
#include <system_error>

namespace portfolio::app {

namespace {

constexpr std::size_t date_column = 0;
constexpr std::size_t account_column = 1;
constexpr std::size_t symbol_column = 2;

const std::vector<std::string> history_header = {"date", "account", "symbol", "type", "units", "amount", "description"};

std::expected<std::vector<std::vector<std::string>>, std::string> read_rows(const std::filesystem::path& path) {
    const auto table = read_csv(path);
    if (!table) {
        return std::unexpected(table.error());
    }
    const auto required = table->columns({"date", "account", "symbol", "type", "units", "amount"});
    if (!required) {
        return std::unexpected(std::format("{}: {}", path.filename().string(), required.error()));
    }
    std::vector<std::vector<std::string>> rows;
    for (std::size_t line = 0; line < table->rows.size(); ++line) {
        std::vector<std::string> row;
        for (const std::string& name : history_header) {
            const auto column = table->column(name);
            row.push_back(column ? table->rows[line][*column] : "");
        }
        const auto date = parse_date(row[date_column]);
        if (!date) {
            return std::unexpected(std::format("{} line {}: {}", path.filename().string(), line + 2, date.error()));
        }
        row[date_column] = format_date(*date);
        rows.push_back(std::move(row));
    }
    return rows;
}

}

std::expected<MergeResult, std::string> merge_transactions(const std::filesystem::path& data_dir,
                                                           const std::filesystem::path& fetched_path) {
    const std::filesystem::path stored_path = data_dir / "history" / "transactions.csv";
    auto fetched = read_rows(fetched_path);
    if (!fetched) {
        return std::unexpected(fetched.error());
    }
    std::vector<std::vector<std::string>> stored;
    if (std::filesystem::exists(stored_path)) {
        auto read = read_rows(stored_path);
        if (!read) {
            return std::unexpected(read.error());
        }
        stored = std::move(*read);
    }

    std::map<std::string, std::string> earliest;
    for (const std::vector<std::string>& row : *fetched) {
        const auto [found, is_new] = earliest.try_emplace(row[account_column], row[date_column]);
        if (!is_new && row[date_column] < found->second) {
            found->second = row[date_column];
        }
    }

    MergeResult result;
    CsvTable merged;
    merged.header = history_header;
    for (std::vector<std::string>& row : *fetched) {
        merged.rows.push_back(std::move(row));
        ++result.fetched;
    }
    for (std::vector<std::string>& row : stored) {
        const auto found = earliest.find(row[account_column]);
        if (found == earliest.end() || row[date_column] < found->second) {
            merged.rows.push_back(std::move(row));
            ++result.kept;
        }
    }
    std::stable_sort(merged.rows.begin(), merged.rows.end(),
                     [](const std::vector<std::string>& a, const std::vector<std::string>& b) {
                         return a[date_column] > b[date_column];
                     });

    std::set<std::string> symbols;
    for (const std::vector<std::string>& row : merged.rows) {
        if (!row[symbol_column].empty()) {
            symbols.insert(row[symbol_column]);
        }
    }
    result.symbols.assign(symbols.begin(), symbols.end());
    if (!merged.rows.empty()) {
        result.first = parse_date(merged.rows.back()[date_column]).value();
    }

    std::error_code error;
    std::filesystem::create_directories(stored_path.parent_path(), error);
    const std::filesystem::path pending = stored_path.parent_path() / "transactions.pending";
    const auto written = write_csv(pending, merged);
    if (!written) {
        return std::unexpected(written.error());
    }
    std::filesystem::rename(pending, stored_path, error);
    if (error) {
        return std::unexpected(std::format("cannot replace {}: {}", stored_path.string(), error.message()));
    }
    return result;
}

}
