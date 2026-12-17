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
    const std::string overview = take(pf_overview(directory.c_str(), ""));
    CHECK(contains(overview, R"("ok":true)"));
    CHECK(contains(overview, R"("dates":["2026-01-01","2026-02-01"])"));
    CHECK(contains(overview, R"("date":"2026-02-01","version":2,"total":277000)"));
    CHECK(contains(overview, R"("label":"U.S. Growth","value":137000)"));
    CHECK(contains(overview, R"("from":"2026-01-01")"));
    CHECK(contains(overview, R"("bought":27000,"sold":-10000,"dividends":0,"price":10000,"cash":-20000,"other":10000)"));
    CHECK(contains(overview, R"("event":"bought","suggested":"bought","reviewed":true)"));
    CHECK(contains(overview, R"("reconciled":false,"open_items":2,"outstanding":30000,"total_items":5)"));

    const std::string first = take(pf_overview(directory.c_str(), "2026-01-01"));
    CHECK(contains(first, R"("version":1,"total":260000)"));
    CHECK_FALSE(contains(first, R"("diff")"));
}

TEST_CASE("reviewing through the interface reconciles the sample") {
    const std::string directory = copy_samples().string();
    const char* date = "2026-02-01";
    CHECK(contains(take(pf_review(directory.c_str(), date, "Brokerage", "CASH", "cash", "paid for AAA, CCC")),
                   R"("ok":true)"));
    CHECK(contains(take(pf_review(directory.c_str(), date, "Plan", "FUND", "other", "")), R"("ok":true)"));
    const std::string overview = take(pf_overview(directory.c_str(), ""));
    CHECK(contains(overview, R"("reconciled":true,"open_items":0,"outstanding":0,"total_items":5)"));
    CHECK(contains(overview, R"("note":"paid for AAA, CCC")"));

    CHECK(contains(take(pf_review(directory.c_str(), date, "Plan", "FUND", "guess", "")), R"("ok":false)"));
}

TEST_CASE("failures come back as json") {
    const std::string missing = take(pf_overview("/nonexistent/portfolio/data", ""));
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
    CHECK(contains(result, R"("added_securities":["AAA","CASH","ZZZ"])"));

    const std::string overview = take(pf_overview(directory.string().c_str(), ""));
    CHECK(contains(overview, R"("name":"New Account","broker":"Other Broker","tax_type":"unknown","value":2000)"));
    CHECK(contains(overview, R"("label":"Uncategorized","value":175000)"));
    CHECK(contains(overview, R"("name":"Plan")"));

    const std::string again = take(pf_import(directory.string().c_str(), positions.string().c_str()));
    CHECK(contains(again, R"("added_accounts":[],"added_securities":[])"));
}
