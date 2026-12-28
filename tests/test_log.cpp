#include "app/life/edit.hpp"
#include "app/life/work_out.hpp"
#include "app/life/life.hpp"
#include "core/csv.hpp"
#include "core/log.hpp"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <string>
#include <vector>

using namespace portfolio;

namespace {

struct Listener {
    std::vector<std::string> lines;

    Listener() {
        set_log_sink([this](LogLevel level, std::string_view text) { lines.push_back(std::string{to_string(level)} + " " + std::string{text}); });
    }
    ~Listener() { set_log_sink({}); }
    Listener(const Listener&) = delete;
    Listener& operator=(const Listener&) = delete;
};

std::filesystem::path fresh_folder() {
    const std::filesystem::path path = std::filesystem::temp_directory_path() / "portfolio-log";
    std::filesystem::remove_all(path);
    std::filesystem::create_directories(path);
    return path;
}

}

TEST_CASE("nothing is logged until something listens") {
    CHECK_FALSE(is_logging());
    log(LogLevel::Info, "unheard");
    const Listener listener;
    CHECK(is_logging());
    CHECK(listener.lines.empty());
}

TEST_CASE("changing a plan is logged without the amount") {
    const std::filesystem::path folder = fresh_folder();
    const Listener listener;
    REQUIRE(app::set_life(folder, "base", "", "expense:Food", "12345"));
    REQUIRE_FALSE(app::set_life(folder, "base", "", "raise", "90"));
    REQUIRE(listener.lines.size() == 2);
    CHECK(listener.lines[0] == "info plan: set base expense:Food of ''");
    CHECK(listener.lines[1].starts_with("warning plan: could not set base raise"));
    CHECK(listener.lines[0].find("12345") == std::string::npos);
}

TEST_CASE("working out a plan is logged with the time it took") {
    const std::filesystem::path folder = fresh_folder();
    REQUIRE(app::set_life(folder, "base", "", "current_age", "40"));
    const Listener listener;
    REQUIRE(app::life(folder, app::Holdings{Money{100}, Money{}, 1.0, Money{}}, std::nullopt));
    REQUIRE(listener.lines.size() == 1);
    CHECK(listener.lines[0].starts_with("info plan: worked out 0 decisions, 0 on, in "));
}

TEST_CASE("a log file grows and starts over when it is large") {
    const std::filesystem::path path = fresh_folder() / "logs" / "portfolio.log";
    REQUIRE(log_to_file(path));
    log(LogLevel::Info, "first {}", 1);
    REQUIRE(log_to_file(path));
    log(LogLevel::Error, "second");
    set_log_sink({});
    const auto text = read_text(path);
    REQUIRE(text);
    CHECK(text->find("info    first 1\n") != std::string::npos);
    CHECK(text->find("error   second\n") != std::string::npos);
    std::filesystem::resize_file(path, 2'000'000);
    REQUIRE(log_to_file(path));
    set_log_sink({});
    CHECK(std::filesystem::file_size(path) == 0);
    CHECK(std::filesystem::exists(path.string() + ".old"));
}
