#include "app/backup.hpp"

#include <algorithm>
#include <ctime>
#include <format>
#include <system_error>
#include <vector>

namespace portfolio::app {

std::expected<std::filesystem::path, std::string> backup(const std::filesystem::path& data_dir,
                                                         const std::filesystem::path& destination,
                                                         std::string_view label) {
    const std::time_t now = std::time(nullptr);
    std::tm local{};
    localtime_r(&now, &local);
    char stamp[32] = {};
    std::strftime(stamp, sizeof stamp, "%Y-%m-%d-%H%M%S", &local);
    const std::filesystem::path target = destination / (std::string{stamp} + "-" + std::string{label});

    std::error_code error;
    std::filesystem::create_directories(target, error);
    if (error) {
        return std::unexpected(std::format("cannot create {}: {}", target.string(), error.message()));
    }
    const auto options =
        std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing;
    for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator{data_dir, error}) {
        const std::string name = entry.path().filename().string();
        const bool is_data_file = entry.is_regular_file() && entry.path().extension() == ".csv";
        const bool is_data_folder =
            entry.is_directory() && (name == "snapshots" || name == "reconciliations" || name == "sources" || name == "history" || name == "plans");
        if (is_data_file || is_data_folder) {
            std::filesystem::copy(entry.path(), target / name, options, error);
            if (error) {
                return std::unexpected(std::format("cannot copy {}: {}", entry.path().string(), error.message()));
            }
        }
    }

    std::vector<std::filesystem::path> existing;
    for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator{destination, error}) {
        if (entry.is_directory()) {
            existing.push_back(entry.path());
        }
    }
    std::sort(existing.begin(), existing.end());
    for (std::size_t i = 0; i + backups_to_keep < existing.size(); ++i) {
        std::filesystem::remove_all(existing[i], error);
    }
    return target;
}

}
