#include "core/log.hpp"

#include <atomic>
#include <fstream>
#include <memory>
#include <mutex>
#include <system_error>
#include <utility>

namespace portfolio {

namespace {

constexpr std::uintmax_t largest_file = 1'000'000;

std::mutex mutex;
LogSink current;
std::atomic<bool> has_sink = false;

}

std::string_view to_string(LogLevel level) {
    switch (level) {
    case LogLevel::Info:
        return "info";
    case LogLevel::Warning:
        return "warning";
    case LogLevel::Error:
        return "error";
    }
    return "";
}

void set_log_sink(LogSink sink) {
    const std::scoped_lock lock{mutex};
    has_sink = static_cast<bool>(sink);
    current = std::move(sink);
}

bool is_logging() {
    return has_sink;
}

void write_log(LogLevel level, std::string_view text) {
    const std::scoped_lock lock{mutex};
    if (current) {
        current(level, text);
    }
}

std::expected<void, std::string> log_to_file(const std::filesystem::path& path) {
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    if (std::filesystem::exists(path, error) && std::filesystem::file_size(path, error) > largest_file) {
        std::filesystem::rename(path, path.string() + ".old", error);
    }
    const auto file = std::make_shared<std::ofstream>(path, std::ios::app);
    if (!*file) {
        return std::unexpected(std::format("cannot write to {}", path.string()));
    }
    set_log_sink([file](LogLevel level, std::string_view text) {
        const auto now = std::chrono::floor<std::chrono::milliseconds>(std::chrono::system_clock::now());
        *file << std::format("{:%F %T}Z {:7} {}\n", now, to_string(level), text) << std::flush;
    });
    return {};
}

}
