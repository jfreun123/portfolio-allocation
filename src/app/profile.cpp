#include "app/profile.hpp"

#include "core/csv.hpp"

#include <utility>

namespace portfolio::app {

std::expected<std::optional<Date>, std::string> birth_date(const std::filesystem::path& data_dir) {
    const std::filesystem::path path = data_dir / "profile.csv";
    if (!std::filesystem::exists(path)) {
        return std::nullopt;
    }
    const auto table = read_csv(path);
    if (!table) {
        return std::unexpected(table.error());
    }
    for (const std::vector<std::string>& cells : table->rows) {
        if (cells.size() == 2 && cells[0] == "birth_date") {
            const auto date = parse_date(cells[1]);
            if (!date) {
                return std::unexpected("profile.csv: " + date.error());
            }
            return *date;
        }
    }
    return std::nullopt;
}

std::expected<void, std::string> set_birth_date(const std::filesystem::path& data_dir, std::optional<Date> date) {
    CsvTable table{{"item", "value"}, {}};
    if (date) {
        table.rows.push_back({"birth_date", format_date(*date)});
    }
    return write_csv(data_dir / "profile.csv", table);
}

int age_on(Date birth, Date day) {
    const int years = static_cast<int>(day.year()) - static_cast<int>(birth.year());
    const bool is_before_birthday = std::pair{day.month(), day.day()} < std::pair{birth.month(), birth.day()};
    return years - (is_before_birthday ? 1 : 0);
}

}
