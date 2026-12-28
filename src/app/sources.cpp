#include "app/sources.hpp"

#include "core/csv.hpp"

#include <cstddef>
#include <format>
#include <fstream>
#include <system_error>

namespace portfolio::app {

namespace {

std::filesystem::path sources_path(const std::filesystem::path& data_dir, Date snapshot) {
    return data_dir / "sources" / (format_date(snapshot) + ".csv");
}

}

std::expected<std::vector<SourceRow>, std::string> read_sources(const std::filesystem::path& data_dir, Date snapshot) {
    const std::filesystem::path path = sources_path(data_dir, snapshot);
    if (!std::filesystem::exists(path)) {
        return std::vector<SourceRow>{};
    }
    const auto table = read_csv(path);
    if (!table) {
        return std::unexpected(table.error());
    }
    const auto columns = table->columns({"account", "source", "reported_total", "as_of"});
    if (!columns) {
        return std::unexpected("sources: " + columns.error());
    }
    const std::vector<std::size_t>& c = *columns;
    std::vector<SourceRow> rows;
    for (const std::vector<std::string>& cells : table->rows) {
        SourceRow row{cells[c[0]], cells[c[1]], std::nullopt, cells[c[3]]};
        if (!cells[c[2]].empty()) {
            const auto total = parse_money(cells[c[2]]);
            if (!total) {
                return std::unexpected(std::format("sources: the total of {} cannot be read: {}", row.account, total.error()));
            }
            row.reported_total = *total;
        }
        rows.push_back(row);
    }
    return rows;
}

std::expected<void, std::string> write_sources(const std::filesystem::path& data_dir, Date snapshot,
                                               const std::vector<SourceRow>& rows) {
    const std::filesystem::path path = sources_path(data_dir, snapshot);
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    if (error) {
        return std::unexpected(std::format("cannot create {}: {}", path.parent_path().string(), error.message()));
    }
    std::ofstream file{path};
    file << "account,source,reported_total,as_of\n";
    for (const SourceRow& row : rows) {
        file << std::format("{},{},{},{}\n", csv_field(row.account), csv_field(row.source),
                            row.reported_total ? plain_money(*row.reported_total) : "", row.as_of);
    }
    file.close();
    if (!file) {
        return std::unexpected(std::format("cannot write {}", path.string()));
    }
    return {};
}

}
