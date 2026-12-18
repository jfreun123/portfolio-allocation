#include "capi/json.hpp"
#include "portfolio_c.h"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <string>

using portfolio::capi::Json;

namespace {

std::string take(char* text) {
    std::string copy = text;
    pf_free(text);
    return copy;
}

bool contains(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}

std::filesystem::path copy_samples() {
    const std::filesystem::path target = std::filesystem::temp_directory_path() / "portfolio_capi_test";
    std::filesystem::remove_all(target);
    std::filesystem::copy(std::filesystem::path{PORTFOLIO_SAMPLES_DIR}, target,
                          std::filesystem::copy_options::recursive);
    return target;
}

}

TEST_CASE("json writer nests, separates and escapes") {
    Json json;
    json.begin_object();
    json.member("name", "say \"hi\"\n");
    json.member_number("count", -3);
    json.key("list");
    json.begin_array();
    json.number(1);
    json.null();
    json.begin_object();
    json.member_boolean("flag", true);
    json.end_object();
    json.end_array();
    json.end_object();
    CHECK(json.text() == R"({"name":"say \"hi\"\n","count":-3,"list":[1,null,{"flag":true}]})");
}

TEST_CASE("overview reports holdings, rollups, changes and reconcile status") {
    const std::string directory = copy_samples().string();
    const std::string overview = take(pf_overview(directory.c_str(), "", ""));
    CHECK(contains(overview, R"("ok":true)"));
    CHECK(contains(overview, R"("dates":["2026-01-01","2026-02-01"])"));
    CHECK(contains(overview, R"("date":"2026-02-01","version":2,"total":277000)"));
    CHECK(contains(overview, R"("label":"U.S. Growth","value":137000)"));
    CHECK(contains(overview, R"("from":"2026-01-01")"));
    CHECK(contains(overview, R"("allocation":[{"label":"U.S. Growth","old_value":100000,"new_value":137000})"));
    CHECK(contains(overview, R"("bought":27000,"sold":-10000,"dividends":0,"price":10000,"cash":-20000,"other":10000)"));
    CHECK(contains(overview, R"("event":"bought","suggested":"bought","reviewed":true)"));
    CHECK(contains(overview, R"("reconciled":false,"open_items":2,"outstanding":30000,"total_items":5)"));

    const std::string first = take(pf_overview(directory.c_str(), "2026-01-01", ""));
    CHECK(contains(first, R"("version":1,"total":260000)"));
    CHECK_FALSE(contains(first, R"("diff")"));
}

TEST_CASE("reviewing through the interface reconciles the sample") {
    const std::string directory = copy_samples().string();
    const char* date = "2026-02-01";
    CHECK(contains(take(pf_review(directory.c_str(), date, "Brokerage", "CASH", "cash", "paid for AAA, CCC")),
                   R"("ok":true)"));
    CHECK(contains(take(pf_review(directory.c_str(), date, "Plan", "FUND", "other", "")), R"("ok":true)"));
    const std::string overview = take(pf_overview(directory.c_str(), "", ""));
    CHECK(contains(overview, R"("reconciled":true,"open_items":0,"outstanding":0,"total_items":5)"));
    CHECK(contains(overview, R"("note":"paid for AAA, CCC")"));

    CHECK(contains(take(pf_review(directory.c_str(), date, "Plan", "FUND", "guess", "")), R"("ok":false)"));
}

TEST_CASE("failures come back as json") {
    const std::string missing = take(pf_overview("/nonexistent/portfolio/data", "", ""));
    CHECK(contains(missing, R"("ok":false)"));
    CHECK(contains(missing, R"("error":)"));
    CHECK(contains(take(pf_import("/nonexistent/portfolio/data", "/nonexistent/export.csv")), R"("ok":false)"));
}

TEST_CASE("an import adds accounts and symbols it has not seen") {
    const std::filesystem::path directory = copy_samples();
    const std::filesystem::path positions = directory / "new-positions.csv";
    {
        std::ofstream file{positions};
        file << "date,account,broker,symbol,description,shares,price,value,cost_basis\n"
                "2026-03-01,Brokerage,,AAA,Alpha Corp,12,115.00,,1250.00\n"
                "2026-03-01,Brokerage,,CASH,Cash,,,350.00,\n"
                "2026-03-01,New Account,Other Broker,ZZZ,Zed Corp,2,10.00,,\n";
    }
    const std::string result = take(pf_import(directory.string().c_str(), positions.string().c_str()));
    CHECK(contains(result, R"("ok":true)"));
    CHECK(contains(result, R"("date":"2026-03-01")"));
    CHECK(contains(result, R"("added_accounts":["New Account"])"));
    CHECK(contains(result, R"("added_securities":["ZZZ"])"));

    const std::string overview = take(pf_overview(directory.string().c_str(), "", ""));
    CHECK(contains(overview, R"("name":"New Account","broker":"Other Broker","tax_type":"unknown","value":2000)"));
    CHECK(contains(overview, R"("label":"Uncategorized","value":2000)"));
    CHECK(contains(overview, R"("label":"U.S. Growth","value":138000)"));
    CHECK(contains(overview, R"("name":"Plan")"));

    const std::string again = take(pf_import(directory.string().c_str(), positions.string().c_str()));
    CHECK(contains(again, R"("added_accounts":[],"added_securities":[])"));
}

TEST_CASE("account labels resolve to known accounts through their aliases") {
    const std::filesystem::path directory = copy_samples();
    {
        std::ofstream file{directory / "accounts.csv"};
        file << "account,broker,tax_type,import_name\n"
                "Brokerage,Example Broker,taxable,\n"
                "Plan,Example Plan,traditional,EXAMPLE LLC|EXAMPLE LLC 401(K) PLAN\n";
    }
    const std::string path = directory.string();
    CHECK(contains(take(pf_resolve_account(path.c_str(), "EXAMPLE LLC 401(K) PLAN")), R"("account":"Plan")"));
    CHECK(contains(take(pf_resolve_account(path.c_str(), "Brokerage")), R"("account":"Brokerage")"));
    CHECK(contains(take(pf_resolve_account(path.c_str(), "Somewhere Else")), R"("account":"")"));
}

TEST_CASE("any earlier snapshot can be compared, without reviews") {
    const std::filesystem::path directory = copy_samples();
    {
        std::ofstream file{directory / "snapshots" / "2026-03-01.csv"};
        file << "account,symbol,name,category,shares,price,value,note\n"
                "Brokerage,AAA,Alpha Corp,U.S. Growth,12,120.00,,\n"
                "Brokerage,CASH,Cash,Cash & Substitutes,,,300.00,\n"
                "Plan,FUND,Plan Fund,International Equity,,,1100.00,\n";
    }
    const std::string path = directory.string();
    const std::string adjacent = take(pf_overview(path.c_str(), "", ""));
    CHECK(contains(adjacent, R"("default_from":"2026-02-01")"));
    CHECK(contains(adjacent, R"("from":"2026-02-01","to":"2026-03-01")"));
    CHECK(contains(adjacent, R"("reviewable":true)"));

    const std::string wide = take(pf_overview(path.c_str(), "", "2026-01-01"));
    CHECK(contains(wide, R"("from":"2026-01-01","to":"2026-03-01")"));
    CHECK(contains(wide, R"("old_total":260000,"new_total":284000)"));
    CHECK(contains(wide, R"("reviewable":false)"));

    CHECK(contains(take(pf_overview(path.c_str(), "2026-02-01", "2026-03-01")), R"("ok":false)"));
}

TEST_CASE("history gives every total and rollup for every snapshot") {
    const std::string directory = copy_samples().string();
    const std::string history = take(pf_history(directory.c_str()));
    CHECK(contains(history, R"("dates":["2026-01-01","2026-02-01"],"total":[260000,277000])"));
    CHECK(contains(history, R"({"name":"Label","series":[{"label":"U.S. Growth","values":[100000,137000]})"));
    CHECK(contains(history, R"({"label":"Brokerage","values":[160000,167000]})"));
    CHECK(contains(history, R"({"label":"traditional","values":[100000,110000]})"));
    CHECK(contains(history, R"({"name":"Group","series":[{"label":"Domestic Equity","values":[100000,137000]})"));
}

TEST_CASE("history separates money put in from money earned") {
    const std::string directory = copy_samples().string();
    const std::string before = take(pf_history(directory.c_str()));
    CHECK(contains(before, R"("contributed":[0,-3000],"earned":[0,10000],"unclassified":[0,10000])"));
    CHECK(contains(before, R"("period_return":[0,387],"cumulative_return":[0,387])"));

    CHECK(contains(take(pf_review(directory.c_str(), "2026-02-01", "", "FUND", "bought", "")), R"("ok":true)"));
    const std::string after = take(pf_history(directory.c_str()));
    CHECK(contains(after, R"("contributed":[0,7000],"earned":[0,10000],"unclassified":[0,0])"));
}

TEST_CASE("labels and tax types can be changed, for every snapshot at once") {
    const std::string directory = copy_samples().string();
    CHECK(contains(take(pf_set_category(directory.c_str(), "AAA", "International Equity")), R"("ok":true)"));
    const std::string latest = take(pf_overview(directory.c_str(), "", ""));
    CHECK(contains(latest, R"("symbol":"AAA","name":"Alpha Corp","category":"International Equity")"));
    CHECK(contains(latest, R"("label":"U.S. Growth","value":5000)"));
    const std::string first = take(pf_overview(directory.c_str(), "2026-01-01", ""));
    CHECK(contains(first, R"("label":"U.S. Growth","value":0)"));

    CHECK(contains(take(pf_set_category(directory.c_str(), "CCC", "Brand New Label")), R"("ok":true)"));
    CHECK(contains(take(pf_overview(directory.c_str(), "", "")), R"("label":"Brand New Label","value":5000)"));
    CHECK(contains(take(pf_set_category(directory.c_str(), "CCC", "")), R"("ok":false)"));

    CHECK(contains(take(pf_set_tax_type(directory.c_str(), "Plan", "roth")), R"("ok":true)"));
    CHECK(contains(take(pf_overview(directory.c_str(), "", "")), R"("name":"Plan","broker":"Example Plan","tax_type":"roth")"));
    CHECK(contains(take(pf_set_tax_type(directory.c_str(), "Plan", "sometimes")), R"("ok":false)"));
    CHECK(contains(take(pf_set_tax_type(directory.c_str(), "Nowhere", "roth")), R"("ok":false)"));
}

TEST_CASE("backups copy the data files and nothing else") {
    const std::filesystem::path directory = copy_samples();
    const std::filesystem::path outside = std::filesystem::temp_directory_path() / "portfolio_capi_backups";
    std::filesystem::remove_all(outside);
    const std::string result = take(pf_backup(directory.string().c_str(), outside.string().c_str()));
    REQUIRE(contains(result, R"("ok":true)"));
    std::size_t folders = 0;
    for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator{outside}) {
        ++folders;
        CHECK(std::filesystem::exists(entry.path() / "accounts.csv"));
        CHECK(std::filesystem::exists(entry.path() / "snapshots" / "2026-02-01.csv"));
        CHECK(std::filesystem::exists(entry.path() / "reconciliations" / "2026-02-01.csv"));
        CHECK_FALSE(std::filesystem::exists(entry.path() / "exports"));
    }
    CHECK(folders == 1);

    const std::filesystem::path positions = directory / "new-positions.csv";
    {
        std::ofstream file{positions};
        file << "date,account,symbol,description,shares,price,value,cost_basis\n"
                "2026-03-01,Brokerage,AAA,Alpha Corp,12,115.00,,\n";
    }
    REQUIRE(contains(take(pf_import(directory.string().c_str(), positions.string().c_str())), R"("ok":true)"));
    std::size_t automatic = 0;
    for (const std::filesystem::directory_entry& entry :
         std::filesystem::directory_iterator{directory / "backups"}) {
        ++automatic;
        CHECK_FALSE(std::filesystem::exists(entry.path() / "snapshots" / "2026-03-01.csv"));
        CHECK(std::filesystem::exists(entry.path() / "snapshots" / "2026-02-01.csv"));
    }
    CHECK(automatic == 1);
}
