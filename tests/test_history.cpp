#include "app/contributions.hpp"
#include "app/ledger.hpp"
#include "app/performance.hpp"
#include "app/sources.hpp"
#include "core/csv.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <string_view>

using namespace portfolio;
using std::chrono::January;
using std::chrono::February;

namespace {

constexpr Date first{std::chrono::year{2026}, January, std::chrono::day{1}};
constexpr Date second{std::chrono::year{2026}, February, std::chrono::day{1}};

std::filesystem::path fresh_samples(std::string_view name) {
    const std::filesystem::path target = std::filesystem::temp_directory_path() / name;
    std::filesystem::remove_all(target);
    std::filesystem::copy(std::filesystem::path{PORTFOLIO_SAMPLES_DIR}, target, std::filesystem::copy_options::recursive);
    return target;
}

void write(const std::filesystem::path& path, std::string_view text) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream file{path};
    file << text;
}

std::map<std::string, std::string> every_file(const std::filesystem::path& folder) {
    std::map<std::string, std::string> found;
    for (const auto& entry : std::filesystem::recursive_directory_iterator{folder}) {
        if (entry.is_regular_file()) {
            found[entry.path().string()] = read_text(entry.path()).value();
        }
    }
    return found;
}

std::string an_account(const std::filesystem::path& folder) {
    return read_csv(folder / "accounts.csv").value().rows.front().front();
}

void write_moves(const std::filesystem::path& folder) {
    const std::string account = an_account(folder);
    write(folder / "history" / "transactions.csv", "date,account,symbol,type,units,amount\n"
                                                   "2026-01-01," + account + ",,CONTRIBUTION,0,10.00\n"
                                                   "2026-01-15," + account + ",,CONTRIBUTION,0,100.00\n"
                                                   "2026-01-20," + account + ",,DIVIDEND,0,5.00\n"
                                                   "2026-03-02," + account + ",,CONTRIBUTION,0,50.00\n");
    write(folder / "history" / "prices.csv", "symbol,date,price\n");
}

}

TEST_CASE("without transactions, performance compares the snapshots and says its flows are not exact") {
    const auto found = app::performance(fresh_samples("portfolio_performance"), false, std::nullopt).value();
    REQUIRE(found.dates.size() == 2);
    CHECK_FALSE(found.has_exact_flows);
    CHECK(found.contributed[1] + found.income[1] + found.price[1] + found.unclassified[1] == found.total[1] - found.total[0]);
    CHECK(found.growth[0] == 1.0);
    CHECK(found.benchmarks.empty());
    for (const app::Dimension& dimension : found.dimensions) {
        Money sum;
        for (const app::LabelledValues& row : dimension.series) {
            sum += row.values[1];
        }
        CHECK(sum == found.total[1] - (dimension.name == "Group" ? Money{30'000} : Money{}));
    }
}

TEST_CASE("with transactions, what was put in and paid out is exact and price is the rest") {
    const auto folder = fresh_samples("portfolio_performance_exact");
    write_moves(folder);
    const auto found = app::performance(folder, false, std::nullopt).value();
    CHECK(found.has_exact_flows);
    CHECK(found.contributed[1] == Money{10'000});
    CHECK(found.income[1] == Money{500});
    CHECK(found.price[1] == found.total[1] - found.total[0] - Money{10'500});
    const double earned = static_cast<double>(found.earned(1).cents);
    CHECK(found.growth[1] == Catch::Approx(1.0 + earned / (static_cast<double>(found.total[0].cents) + 5'000.0)));
    CHECK(found.average_invested == Catch::Approx(static_cast<double>(found.total[0].cents) + 10'000.0 * 17.0 / 31.0));
}

TEST_CASE("performance has to start before the latest snapshot, and reports files it cannot read") {
    const auto folder = fresh_samples("portfolio_performance_errors");
    CHECK_FALSE(app::performance(folder, false, second).has_value());
    CHECK(app::performance(folder, false, first).has_value());
    write(folder / "securities.csv", "not,what,it,should,be\n1,2\n");
    CHECK_FALSE(app::performance(folder, false, std::nullopt).has_value());
}

TEST_CASE("contributions leave no month out") {
    const auto folder = fresh_samples("portfolio_contributions");
    CHECK(app::contributions(folder).value().months.empty());
    write_moves(folder);
    const auto found = app::contributions(folder).value();
    REQUIRE(found.months.size() == 3);
    REQUIRE(found.accounts.size() == 1);
    CHECK(found.accounts[0].deposits == std::vector<Money>{Money{11'000}, Money{}, Money{5'000}});
    CHECK(found.income == std::vector<Money>{Money{500}, Money{}, Money{}});
}

TEST_CASE("reading the ledger, performance or contributions changes no file") {
    const auto folder = fresh_samples("portfolio_read_only");
    write_moves(folder);
    const auto before = every_file(folder);
    CHECK(app::read_ledger(folder).has_value());
    CHECK(app::performance(folder, true, std::nullopt).has_value());
    CHECK(app::contributions(folder).has_value());
    CHECK(every_file(folder) == before);
}

TEST_CASE("sources that are missing are empty, and ones that cannot be read are an error") {
    const auto folder = fresh_samples("portfolio_sources");
    CHECK(app::read_sources(folder, first).value().empty());
    write(folder / "sources" / "2026-01-01.csv", "account,source\n\"never closed");
    CHECK_FALSE(app::read_sources(folder, first).has_value());
}

TEST_CASE("an appended row leaves columns nobody named empty") {
    const auto folder = fresh_samples("portfolio_append");
    const auto path = folder / "small.csv";
    write(path, "a,b,c\n1,2,3\n");
    REQUIRE(append_row(path, read_csv(path).value(), {{"c", "x,y"}, {"a", "4"}}).has_value());
    const CsvTable table = read_csv(path).value();
    REQUIRE(table.rows.size() == 2);
    CHECK(table.rows[1] == std::vector<std::string>{"4", "", "x,y"});
    CHECK(has_value(table, 0, "4"));
    CHECK_FALSE(has_value(table, 1, "4"));
}
