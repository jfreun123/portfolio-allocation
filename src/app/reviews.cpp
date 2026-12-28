#include "app/reviews.hpp"

#include "core/csv.hpp"

#include <format>
#include <fstream>
#include <system_error>

namespace portfolio::app {

std::expected<void, std::string> add_review(const std::filesystem::path& data_dir, Date snapshot,
                                            const oop::Review& review) {
    const std::filesystem::path directory = data_dir / "reconciliations";
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    if (error) {
        return std::unexpected(std::format("cannot create {}: {}", directory.string(), error.message()));
    }
    const std::filesystem::path path = directory / (format_date(snapshot) + ".csv");
    const bool is_new = !std::filesystem::exists(path);

    std::ofstream file{path, std::ios::app};
    if (is_new) {
        file << "account,symbol,event,note\n";
    }
    file << std::format("{},{},{},{}\n", csv_field(review.account), csv_field(review.symbol),
                        oop::to_string(review.event), csv_field(review.note));
    file.close();
    if (!file) {
        return std::unexpected(std::format("cannot write {}", path.string()));
    }
    return {};
}

}
