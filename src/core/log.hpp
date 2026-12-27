/*
 * One log for the whole engine. It is off until something listens: the app
 * points it at a file, a test at its own list, and the rest pay nothing.
 *
 * A line says what happened and how long it took. It names decisions, but gives
 * no saved amounts. Text that was refused can appear in the reason.
 *
 * log_to_file starts over once the file passes a megabyte, keeping the one
 * before it with .old on the end. Safe to call from any thread.
 */
#pragma once

#include <chrono>
#include <expected>
#include <filesystem>
#include <format>
#include <functional>
#include <string>
#include <string_view>

namespace portfolio {

enum class LogLevel { Info, Warning, Error };

using LogSink = std::function<void(LogLevel, std::string_view)>;

std::string_view to_string(LogLevel level);
void set_log_sink(LogSink sink);
bool is_logging();
void write_log(LogLevel level, std::string_view text);
std::expected<void, std::string> log_to_file(const std::filesystem::path& path);

template <typename... Args>
void log(LogLevel level, std::format_string<const Args&...> text, const Args&... args) {
    if (is_logging()) {
        write_log(level, std::format(text, args...));
    }
}

class Stopwatch {
public:
    double milliseconds() const {
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start_).count();
    }

private:
    std::chrono::steady_clock::time_point start_ = std::chrono::steady_clock::now();
};

}
