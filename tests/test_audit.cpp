#include "app/audit.hpp"
#include "app/import_file.hpp"
#include "app/sources.hpp"
#include "app/verify.hpp"
#include "core/date.hpp"
#include "oop/loader.hpp"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

using namespace portfolio;

namespace {

std::filesystem::path fresh_samples(std::string_view name) {
    const std::filesystem::path target = std::filesystem::temp_directory_path() / name;
    std::filesystem::remove_all(target);
    std::filesystem::copy(std::filesystem::path{PORTFOLIO_SAMPLES_DIR}, target,
                          std::filesystem::copy_options::recursive);
    return target;
}

void write(const std::filesystem::path& path, std::string_view text) {
    std::ofstream file{path};
    file << text;
}

app::AuditReport audit_latest(const std::filesystem::path& directory) {
    const auto scheme = oop::read_categories(directory).value();
    const auto dates = oop::list_snapshots(directory).value();
    return app::audit(directory, scheme, dates, dates.back()).value();
}

const app::Check& check_named(const app::AuditReport& report, std::string_view start) {
    for (const app::Check& check : report.checks) {
        if (check.name.starts_with(start)) {
            return check;
        }
    }
    FAIL("no check starting with " << start);
    return report.checks.front();
}

constexpr std::string_view positions =
    "date,account,broker,symbol,description,shares,price,value,cost_basis,account_total\n"
    "2026-03-01,Brokerage,Example Broker,AAA,Alpha Corp,12,115.00,,1250.00,1778.00\n"
    "2026-03-01,Brokerage,Example Broker,CCC,Gamma Corp,1,48.00,,50.00,1778.00\n"
    "2026-03-01,Brokerage,Example Broker,CASH,Cash,,,350.00,,1778.00\n";

}

TEST_CASE("a clean snapshot passes every hard check") {
    const std::filesystem::path directory = fresh_samples("portfolio_audit_clean");
    const app::AuditReport report = audit_latest(directory);
    CHECK(report.passed());
    CHECK(report.failed == 0);
    CHECK(check_named(report, "Totals add up").verdict == app::Verdict::Pass);
    CHECK(check_named(report, "Both calculation engines agree on the total").verdict == app::Verdict::Pass);
    CHECK(check_named(report, "Both calculation engines agree on what changed").verdict == app::Verdict::Pass);
    CHECK(check_named(report, "The changes add up").verdict == app::Verdict::Pass);
    CHECK(check_named(report, "Each account matches").verdict == app::Verdict::Warn);
    CHECK(check_named(report, "No price or share count").verdict == app::Verdict::Pass);
}

TEST_CASE("an import records broker totals and the audit holds accounts to them") {
    const std::filesystem::path directory = fresh_samples("portfolio_audit_totals");
    write(directory / "new.csv", positions);
    const auto summary = app::import_file(directory, directory / "new.csv");
    REQUIRE(summary.has_value());
    CHECK(summary->warnings.empty());

    const Date date = parse_date("2026-03-01").value();
    const std::vector<app::SourceRow> rows = app::read_sources(directory, date).value();
    REQUIRE(rows.size() == 2);
    CHECK(rows[0].account == "Brokerage");
    CHECK(rows[0].source == "positions file");
    CHECK(rows[0].reported_total.value() == Money{177800});
    CHECK(rows[0].as_of == "2026-03-01");
    CHECK(rows[1].account == "Plan");
    CHECK(rows[1].as_of == "2026-02-01");

    const app::AuditReport clean = audit_latest(directory);
    CHECK(clean.passed());
    CHECK(check_named(clean, "Each account matches").verdict == app::Verdict::Pass);
    CHECK(check_named(clean, "Every account was refreshed").verdict == app::Verdict::Warn);
    CHECK(check_named(clean, "Every holding has a label").verdict == app::Verdict::Pass);

    std::vector<app::SourceRow> tampered = rows;
    tampered[0].reported_total = Money{187800};
    REQUIRE(app::write_sources(directory, date, tampered).has_value());
    const app::AuditReport wrong = audit_latest(directory);
    CHECK_FALSE(wrong.passed());
    CHECK(check_named(wrong, "Each account matches").verdict == app::Verdict::Fail);
}

TEST_CASE("an import warns when positions do not add up to the broker's total") {
    const std::filesystem::path directory = fresh_samples("portfolio_audit_warning");
    std::string text{positions};
    std::size_t at = text.find("1778.00");
    while (at != std::string::npos) {
        text.replace(at, 7, "2778.00");
        at = text.find("1778.00", at);
    }
    write(directory / "new.csv", text);
    const auto summary = app::import_file(directory, directory / "new.csv");
    REQUIRE(summary.has_value());
    REQUIRE(summary->warnings.size() == 1);
    CHECK(summary->warnings[0].find("Brokerage") != std::string::npos);
    CHECK_FALSE(audit_latest(directory).passed());
}

TEST_CASE("large moves are flagged without failing") {
    const std::filesystem::path directory = fresh_samples("portfolio_audit_moves");
    write(directory / "snapshots" / "2026-03-01.csv",
          "account,symbol,name,category,shares,price,value,note\n"
          "Brokerage,AAA,Alpha Corp,U.S. Growth,20,60.00,,\n"
          "Brokerage,CCC,Gamma Corp,U.S. Growth,1,51.00,,\n"
          "Brokerage,CASH,Cash,Cash & Substitutes,,,300.00,\n"
          "Plan,FUND,Plan Fund,International Equity,,,1100.00,\n");
    const app::AuditReport report = audit_latest(directory);
    CHECK(report.passed());
    const app::Check& moves = check_named(report, "No price or share count");
    CHECK(moves.verdict == app::Verdict::Warn);
    CHECK(moves.detail.find("AAA in Brokerage price") != std::string::npos);
    CHECK(moves.detail.find("AAA in Brokerage shares") != std::string::npos);
    CHECK(moves.detail.find("CCC") == std::string::npos);
}

TEST_CASE("a distribution that lowers the price and adds shares is not an unusual move") {
    const std::filesystem::path directory = fresh_samples("portfolio_audit_payout");
    write(directory / "snapshots" / "2026-03-01.csv",
          "account,symbol,name,category,shares,price,value,note\n"
          "Brokerage,AAA,Alpha Corp,U.S. Growth,16,82.50,,\n"
          "Brokerage,CCC,Gamma Corp,U.S. Growth,1,50.00,,\n"
          "Brokerage,CASH,Cash,Cash & Substitutes,,,300.00,\n"
          "Plan,FUND,Plan Fund,International Equity,,,1100.00,\n");
    CHECK(check_named(audit_latest(directory), "No price or share count").verdict == app::Verdict::Warn);

    std::filesystem::create_directories(directory / "history");
    write(directory / "history" / "transactions.csv",
          "date,account,symbol,type,units,amount\n"
          "2026-02-10,Brokerage,AAA,DIVIDEND,0,330.00\n"
          "2026-02-10,Brokerage,AAA,BUY,4,-330.00\n");
    const app::AuditReport explained = audit_latest(directory);
    const app::Check& moves = check_named(explained, "No price or share count");
    CHECK(moves.verdict == app::Verdict::Pass);
    CHECK(moves.detail.find("AAA in Brokerage paid out $330.00") != std::string::npos);
    CHECK(check_named(explained, "Gains by account").verdict == app::Verdict::Pass);

    write(directory / "history" / "transactions.csv",
          "date,account,symbol,type,units,amount\n2026-02-10,Brokerage,AAA,DIVIDEND,0,12.00\n");
    const app::AuditReport unexplained = audit_latest(directory);
    CHECK(check_named(unexplained, "No price or share count").verdict == app::Verdict::Warn);
}

TEST_CASE("a snapshot is checked against a broker file position by position") {
    const std::filesystem::path directory = fresh_samples("portfolio_audit_verify");
    write(directory / "new.csv", positions);
    REQUIRE(app::import_file(directory, directory / "new.csv").has_value());

    const auto same = app::verify_against(directory, directory / "new.csv");
    REQUIRE(same.has_value());
    CHECK(same->positions_checked == 3);
    CHECK(same->mismatches.empty());

    write(directory / "other.csv",
          "date,account,symbol,description,shares,price,value,cost_basis\n"
          "2026-03-01,Brokerage,AAA,Alpha Corp,12.5,115.50,,\n"
          "2026-03-01,Brokerage,CCC,Gamma Corp,1,60.00,,\n"
          "2026-03-01,Brokerage,DDD,Delta Corp,3,10.00,,\n"
          "2026-03-01,Elsewhere,AAA,Alpha Corp,1,115.00,,\n");
    const auto different = app::verify_against(directory, directory / "other.csv");
    REQUIRE(different.has_value());
    REQUIRE(different->mismatches.size() == 5);
    CHECK(different->mismatches[0].what == "share count differs");
    CHECK(different->mismatches[0].in_snapshot == "12.0000");
    CHECK(different->mismatches[0].in_file == "12.5000");
    CHECK(different->mismatches[1].symbol == "CCC");
    CHECK(different->mismatches[2].what == "position is not in the snapshot");
    CHECK(different->mismatches[3].what == "position is not in the file");
    CHECK(different->mismatches[3].symbol == "CASH");
    CHECK(different->mismatches[4].what == "account is not in the snapshot");

    CHECK_FALSE(app::verify_against(directory, directory / "missing.csv").has_value());
}
