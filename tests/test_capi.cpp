#include "capi/json.hpp"
#include "portfolio_c.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <filesystem>
#include <format>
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
    const std::string history = take(pf_history(directory.c_str(), 0, ""));
    CHECK(contains(history, R"("dates":["2026-01-01","2026-02-01"],"estimated":[false,false],"total":[260000,277000])"));
    CHECK(contains(history, R"({"name":"Label","series":[{"label":"U.S. Growth","values":[100000,137000]})"));
    CHECK(contains(history, R"({"label":"Brokerage","values":[160000,167000]})"));
    CHECK(contains(history, R"({"label":"traditional","values":[100000,110000]})"));
    CHECK(contains(history, R"({"name":"Group","series":[{"label":"Domestic Equity","values":[100000,137000]})"));
}

TEST_CASE("history separates money put in from money earned") {
    const std::string directory = copy_samples().string();
    const std::string before = take(pf_history(directory.c_str(), 0, ""));
    CHECK(contains(before, R"("contributed":[0,-3000],"earned":[0,10000],"unclassified":[0,10000])"));
    CHECK(contains(before, R"("period_return":[0,387],"cumulative_return":[0,387])"));

    CHECK(contains(take(pf_review(directory.c_str(), "2026-02-01", "", "FUND", "bought", "")), R"("ok":true)"));
    const std::string after = take(pf_history(directory.c_str(), 0, ""));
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

TEST_CASE("weekly estimates are rebuilt from transactions and prices") {
    const std::filesystem::path directory = copy_samples();
    std::filesystem::create_directories(directory / "history");
    {
        std::ofstream file{directory / "history" / "transactions.csv"};
        file << "date,account,symbol,type,units,amount\n"
                "2026-01-20,Brokerage,AAA,BUY,2,-220.00\n"
                "2026-01-21,Brokerage,BBB,SELL,-5,100.00\n"
                "2026-01-22,Brokerage,CCC,BUY,1,-50.00\n"
                "2026-01-23,Brokerage,,WITHDRAWAL,,-30.00\n"
                "2025-12-15,Brokerage,AAA,BUY,4,-380.00\n"
                "2025-12-15,Brokerage,,CONTRIBUTION,,400.00\n";
    }
    {
        std::ofstream file{directory / "history" / "prices.csv"};
        file << "symbol,date,price\n"
                "AAA,2025-12-19,96.00\nAAA,2026-01-09,101.00\nAAA,2026-01-16,104.00\nAAA,2026-01-23,108.00\n"
                "BBB,2026-01-09,21.00\nBBB,2026-01-16,22.00\n"
                "CCC,2026-01-23,49.00\n";
    }
    const std::string path = directory.string();
    const std::string built = take(pf_build_estimates(path.c_str(), "2025-12-01"));
    CHECK(contains(built, R"("ok":true,"weeks":9,"first":"2025-12-05","last":"2026-01-30","transactions":6)"));
    CHECK(contains(built, R"("mismatches":[])"));
    CHECK(contains(built, "Plan has no transaction history"));

    const auto read = [&](const char* name) {
        std::ifstream file{directory / "estimates" / name};
        return std::string{std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{}};
    };
    const std::string mid_january = read("2026-01-16.csv");
    CHECK(contains(mid_january, "Brokerage,AAA,Alpha Corp,U.S. Growth,10.0000,104.0000"));
    CHECK(contains(mid_january, "Brokerage,BBB,Beta Corp,International Equity,5.0000,22.0000"));
    CHECK_FALSE(contains(mid_january, "CCC"));
    CHECK(contains(mid_january, "Brokerage,CASH,Cash,Cash & Substitutes,,,500.00"));
    CHECK(contains(mid_january, "Plan,FUND,Plan Fund,International Equity,,,1100.00"));

    const std::string late_january = read("2026-01-23.csv");
    CHECK(contains(late_january, "Brokerage,AAA,Alpha Corp,U.S. Growth,12.0000,108.0000"));
    CHECK_FALSE(contains(late_january, "BBB"));
    CHECK(contains(late_january, "Brokerage,CCC,Gamma Corp,U.S. Growth,1.0000,49.0000"));
    CHECK(contains(late_january, "Brokerage,CASH,Cash,Cash & Substitutes,,,300.00"));

    const std::string early_december = read("2025-12-05.csv");
    CHECK(contains(early_december, "Brokerage,AAA,Alpha Corp,U.S. Growth,6.0000,95.0000"));
    CHECK(contains(early_december, "Brokerage,CASH,Cash,Cash & Substitutes,,,480.00"));
    CHECK_FALSE(std::filesystem::exists(directory / "estimates" / "2026-02-06.csv"));

    const std::string real_only = take(pf_history(path.c_str(), 0, ""));
    CHECK(contains(real_only, R"("dates":["2026-01-01","2026-02-01"])"));
    const std::string weekly = take(pf_history(path.c_str(), 1, ""));
    CHECK(contains(weekly, R"("dates":["2025-12-05","2025-12-12","2025-12-19","2025-12-26","2026-01-01","2026-01-02")"));
    CHECK(contains(weekly, R"("estimated":[true,true,true,true,false,true,true,true,true,true,false])"));
    CHECK(contains(take(pf_overview(path.c_str(), "", "")), R"("dates":["2026-01-01","2026-02-01"])"));
}

TEST_CASE("a transaction history that does not explain the holdings is reported") {
    const std::filesystem::path directory = copy_samples();
    std::filesystem::create_directories(directory / "history");
    {
        std::ofstream file{directory / "history" / "transactions.csv"};
        file << "date,account,symbol,type,units,amount\n2026-01-20,Brokerage,AAA,BUY,1,-110.00\n";
    }
    const std::string built = take(pf_build_estimates(directory.string().c_str(), "2026-01-01"));
    CHECK(contains(built, R"({"date":"2026-01-01","account":"Brokerage","symbol":"AAA","held":"10.0000","rebuilt":"11.0000"})"));
    CHECK(contains(built, R"("symbol":"BBB","held":"5.0000","rebuilt":"0.0000")"));
}

TEST_CASE("transactions dated a snapshot's own day that posted after it are not a mismatch") {
    const std::filesystem::path directory = copy_samples();
    std::filesystem::create_directories(directory / "history");
    const auto write = [&](const char* first_day) {
        std::ofstream file{directory / "history" / "transactions.csv"};
        file << "date,account,symbol,type,units,amount\n" << first_day
             << "2026-01-21,Brokerage,BBB,SELL,-5,100.00\n"
                "2026-01-22,Brokerage,CCC,BUY,1,-50.00\n"
                "2026-01-23,Brokerage,,WITHDRAWAL,,-30.00\n";
    };
    const std::string path = directory.string();

    write("2026-01-01,Brokerage,AAA,BUY,2,-220.00\n");
    const std::string late = take(pf_build_estimates(path.c_str(), "2026-01-01"));
    CHECK(contains(late, R"("mismatches":[])"));
    CHECK(contains(late, "AAA in Brokerage: 2.0000 shares dated 2026-01-01 posted after that day's snapshot was taken"));
    CHECK(contains(late, "Brokerage cash: -220.00 dated 2026-01-01 posted after that day's snapshot was taken"));
    const std::string audit = take(pf_overview(path.c_str(), "", ""));
    CHECK(contains(audit, "allowing for Brokerage cash: -220.00 dated 2026-01-01"));

    write("2026-01-01,Brokerage,AAA,BUY,3,-220.00\n");
    const std::string wrong = take(pf_build_estimates(path.c_str(), "2026-01-01"));
    CHECK(contains(wrong, R"("symbol":"AAA","held":"10.0000","rebuilt":"12.0000")"));
    CHECK_FALSE(contains(wrong, "AAA in Brokerage"));
}

TEST_CASE("a week that starts at an estimate takes its deposits and income from the transactions") {
    const std::filesystem::path directory = copy_samples();
    std::filesystem::create_directories(directory / "history");
    {
        std::ofstream file{directory / "history" / "transactions.csv"};
        file << "date,account,symbol,type,units,amount\n"
                "2025-12-23,Brokerage,AAA,DIVIDEND,0,15.00\n"
                "2025-12-24,Brokerage,,TRANSFER,,40.00\n";
    }
    {
        std::ofstream file{directory / "history" / "prices.csv"};
        file << "symbol,date,price\nAAA,2025-12-19,96.00\nBBB,2025-12-19,21.00\n";
    }
    const std::string path = directory.string();
    CHECK(contains(take(pf_build_estimates(path.c_str(), "2025-12-19")), R"("ok":true)"));
    const std::string weekly = take(pf_history(path.c_str(), 1, ""));
    CHECK(contains(weekly, R"("dates":["2025-12-19","2025-12-26","2026-01-01")"));
    CHECK(contains(weekly, R"("contributed":[0,4000,0,)"));
    CHECK(contains(weekly, R"("income":[0,1500,0,)"));
}

TEST_CASE("an index fund is compared by replaying the same deposits into it") {
    const std::filesystem::path directory = copy_samples();
    std::filesystem::create_directories(directory / "history");
    {
        std::ofstream file{directory / "history" / "transactions.csv"};
        file << "date,account,symbol,type,units,amount\n"
                "2025-12-20,Brokerage,,TRANSFER,,50.00\n"
                "2026-01-10,Brokerage,,TRANSFER,,400.00\n"
                "2026-01-12,Brokerage,,TRANSFER,,-100.00\n"
                "2026-01-12,Plan,,TRANSFER,,100.00\n"
                "2026-02-01,Plan,,CONTRIBUTION,,70.00\n";
    }
    const std::string path = directory.string();
    CHECK(contains(take(pf_history(path.c_str(), 0, "")), R"("benchmarks":[])"));
    {
        std::ofstream file{directory / "history" / "benchmarks.csv"};
        file << "symbol,name,date,price\n"
                "IDX,Index,2025-12-31,100.00\nIDX,Index,2026-01-09,80.00\n"
                "IDX,Index,2026-01-12,100.00\nIDX,Index,2026-01-30,110.00\n"
                "OLD,Stopped,2025-11-01,50.00\n"
                "NEW,Too new,2026-01-20,50.00\nNEW,Too new,2026-01-30,55.00\n";
    }
    const std::string history = take(pf_history(path.c_str(), 0, ""));
    CHECK(contains(history, R"("average_invested":288387,)"));
    CHECK(contains(
        history,
        R"("benchmarks":[{"symbol":"IDX","name":"Index","fund_return":1000,"dollar_return":1422,"values":[260000,348000]}])"));
}

TEST_CASE("gains split what was earned by account and by label, and add up") {
    const std::filesystem::path directory = copy_samples();
    const std::string path = directory.string();
    CHECK(contains(take(pf_gains(path.c_str())), R"("periods":[],"accounts":[],"labels":[])"));
    std::filesystem::create_directories(directory / "history");
    {
        std::ofstream file{directory / "history" / "transactions.csv"};
        file << "date,account,symbol,type,units,amount\n"
                "2026-01-20,Brokerage,AAA,BUY,2,-220.00\n"
                "2026-01-21,Brokerage,BBB,SELL,-5,100.00\n"
                "2026-01-22,Brokerage,CCC,BUY,1,-50.00\n"
                "2026-01-23,Brokerage,,WITHDRAWAL,,-30.00\n";
    }
    const std::string gains = take(pf_gains(path.c_str()));
    CHECK(contains(gains, R"("to":"2026-02-01","periods":[{"name":"1 month","from":"2026-01-01"}])"));
    CHECK(contains(gains, R"({"label":"Brokerage","value":167000,"gain":[10000],"has_rate":[true],"rate":[628]})"));
    CHECK(contains(gains, R"({"label":"Plan","value":110000,"gain":[10000],"has_rate":[true],"rate":[1000]})"));
    CHECK(contains(gains, R"({"label":"U.S. Growth","value":137000,"gain":[10000],"has_rate":[true],"rate":[908]})"));
    CHECK(contains(
        gains, R"({"label":"International Equity","value":110000,"gain":[10000],"has_rate":[true],"rate":[939]})"));
    CHECK(contains(gains, R"({"label":"Cash & Substitutes","value":30000,"gain":[0],"has_rate":[true],"rate":[0]})"));
    CHECK(contains(gains, R"({"account":"Brokerage","category":"U.S. Growth","row":{"label":"AAA","value":132000,"gain":[10000])"));
    CHECK(contains(gains, R"({"account":"Plan","category":"International Equity","row":{"label":"FUND","value":110000,"gain":[10000])"));
    CHECK(contains(gains, R"("total":{"label":"Everything","value":277000,"gain":[20000],"has_rate":[true],"rate":[772]})"));
}

TEST_CASE("year to date runs from the close of the year before") {
    const std::filesystem::path directory = copy_samples();
    std::filesystem::rename(directory / "snapshots" / "2026-01-01.csv", directory / "snapshots" / "2025-12-31.csv");
    std::filesystem::create_directories(directory / "history");
    std::ofstream{directory / "history" / "transactions.csv"} << "date,account,symbol,type,units,amount\n"
                                                                 "2025-12-31,Plan,,TRANSFER,,500.00\n"
                                                                 "2026-01-02,Plan,,TRANSFER,,40.00\n";
    const std::string gains = take(pf_gains(directory.string().c_str()));
    CHECK(contains(gains, R"({"name":"Year to date","from":"2025-12-31"}])"));
    CHECK(contains(gains, R"({"label":"Plan","value":110000,"gain":[-4000,6000])"));
}

TEST_CASE("history can start on an exact date and earns what gains says for the same period") {
    const std::filesystem::path directory = copy_samples();
    std::filesystem::rename(directory / "snapshots" / "2026-01-01.csv", directory / "snapshots" / "2025-12-20.csv");
    std::filesystem::create_directories(directory / "history");
    std::ofstream{directory / "history" / "transactions.csv"} << "date,account,symbol,type,units,amount\n"
                                                                 "2025-12-20,Brokerage,,TRANSFER,,70.00\n"
                                                                 "2025-12-28,Brokerage,,TRANSFER,,60.00\n"
                                                                 "2026-01-10,Brokerage,AAA,BUY,2,-220.00\n"
                                                                 "2026-01-12,Brokerage,,TRANSFER,,40.00\n";
    std::ofstream{directory / "history" / "prices.csv"} << "symbol,date,price\nAAA,2025-12-31,90.00\n";
    const std::string path = directory.string();
    const std::string gains = take(pf_gains(path.c_str()));
    CHECK(contains(gains, R"("name":"Year to date","from":"2025-12-31")"));
    const std::string history = take(pf_history(path.c_str(), 0, "2025-12-31"));
    CHECK(contains(history, R"("dates":["2025-12-31","2026-02-01"],"estimated":[true,false])"));
    CHECK(contains(history, R"("contributed":[0,4000])"));
    const auto after = [](const std::string& text, const std::string& key) {
        const std::size_t start = text.find(key) + key.size();
        return text.substr(start, text.find_first_of(",]", start) - start);
    };
    const std::string total = gains.substr(gains.find(R"("total":)"));
    const std::string year_to_date = total.substr(total.find(R"("gain":[)") + 8);
    CHECK(after(history, R"("earned":[0,)") == year_to_date.substr(year_to_date.find(',') + 1, year_to_date.find(']') - year_to_date.find(',') - 1));

    CHECK(contains(take(pf_history(path.c_str(), 0, "2025-12-20")), R"("estimated":[false,false])"));
    CHECK(contains(take(pf_history(path.c_str(), 0, "2026-02-01")), R"("ok":false)"));
    CHECK(contains(take(pf_history(path.c_str(), 0, "soon")), R"("ok":false)"));
}

TEST_CASE("swings are split between the holdings that caused them") {
    const std::filesystem::path directory = copy_samples();
    std::filesystem::create_directories(directory / "history");
    std::ofstream{directory / "accounts.csv"} << "account,broker,tax_type\nBrokerage,Example Broker,taxable\n";
    std::filesystem::remove_all(directory / "snapshots");
    std::filesystem::create_directories(directory / "snapshots");
    std::ofstream{directory / "snapshots" / "2026-07-03.csv"}
        << "account,symbol,name,category,shares,price,value,note\n"
           "Brokerage,AAA,Alpha,U.S. Growth,1,100.00,,\n"
           "Brokerage,BBB,Beta,International Equity,1,100.00,,\n"
           "Brokerage,CASH,Cash,Cash & Substitutes,,,200.00,\n";
    std::ofstream{directory / "history" / "transactions.csv"} << "date,account,symbol,type,units,amount\n";
    {
        std::ofstream file{directory / "history" / "prices.csv"};
        file << "symbol,date,price\n";
        std::chrono::sys_days day = std::chrono::year{2026} / 1 / 2;
        for (int week = 0; week <= 26; ++week) {
            const std::string date = std::format("{:%F}", day);
            file << "AAA," << date << (week % 2 == 0 ? ",100.00\n" : ",106.00\n");
            file << "BBB," << date << (week % 2 == 0 ? ",100.00\n" : ",98.00\n");
            day += std::chrono::days{7};
        }
    }
    const std::string path = directory.string();
    const std::string swings = take(pf_swings(path.c_str(), "2026-01-01"));
    CHECK(contains(swings, R"("weeks":26)"));
    CHECK(contains(swings, R"({"category":"U.S. Growth","label":"AAA","money":2562,"swing":15000})"));
    CHECK(contains(swings, R"({"category":"International Equity","label":"BBB","money":2463,"swing":-5000})"));
    CHECK(contains(swings, R"("label":"Cash","money":4975,"swing":0})"));
    CHECK(contains(take(pf_swings(path.c_str(), "2026-03-01")), R"("weeks":0,"labels":[],"holdings":[])"));
}

TEST_CASE("the yearly review keeps what was typed and fills in the rest") {
    const std::filesystem::path directory = copy_samples();
    std::filesystem::rename(directory / "snapshots" / "2026-01-01.csv", directory / "snapshots" / "2025-12-31.csv");
    std::filesystem::create_directories(directory / "history");
    std::ofstream{directory / "history" / "transactions.csv"} << "date,account,symbol,type,units,amount\n"
                                                                 "2025-12-31,Brokerage,,TRANSFER,,500.00\n"
                                                                 "2026-02-01,Brokerage,,TRANSFER,,40.00\n"
                                                                 "2026-02-01,Plan,,TRANSFER,,10.00\n";
    const std::string path = directory.string();
    const auto set = [&](const char* year, const char* field, const char* value) {
        return take(pf_set_year(path.c_str(), year, field, value));
    };
    CHECK(contains(set("2025", "income", "$129,272"), R"("ok":true)"));
    CHECK(contains(set("2025", "performance", "18.27%"), R"("ok":true)"));
    CHECK(contains(set("2025", "net_worth", "2,000"), R"("ok":true)"));
    CHECK(contains(set("2025", "notes", "New job, moved"), R"("ok":true)"));
    CHECK(contains(set("2024", "net_worth", "1000"), R"("ok":true)"));
    CHECK(contains(set("2026", "outside", "100"), R"("ok":true)"));
    CHECK(contains(set("2026", "income", "lots"), R"("ok":false)"));
    CHECK(contains(set("2026", "salary", "1"), R"("ok":false)"));
    CHECK(contains(set("soon", "income", "1"), R"("ok":false)"));

    const std::string review = take(pf_years(path.c_str(), ""));
    CHECK(contains(review, R"("account":"Brokerage","broker":"Example Broker","accounts":["Brokerage"])"));
    CHECK(contains(review, R"({"year":2024,"filled_through":"","income":{"typed":null,"filled":null})"));
    CHECK(contains(review, R"("income":{"typed":12927200,"filled":null})"));
    CHECK(contains(review, R"("performance":{"typed":1827,"filled":null})"));
    CHECK(contains(review, R"("net_worth":{"typed":200000,"filled":260000},"change":100000,"change_rate":10000,"notes":"New job, moved")"));
    CHECK(contains(review, R"("contribution":{"typed":null,"filled":4000})"));
    CHECK(contains(review, R"("net_worth":{"typed":null,"filled":287000},"change":87000,"change_rate":4350)"));

    set("2026", "contribution", "12.50");
    CHECK(contains(take(pf_years(path.c_str(), "*")), R"("contribution":{"typed":1250,"filled":4000})"));
    set("2024", "net_worth", "");
    CHECK_FALSE(contains(take(pf_years(path.c_str(), "")), R"("year":2024)"));
}

TEST_CASE("a fetched window of transactions is merged into the stored history") {
    const std::filesystem::path directory = copy_samples();
    const std::filesystem::path stored = directory / "history" / "transactions.csv";
    const std::filesystem::path fetched = directory / "fetched.csv";
    std::filesystem::create_directories(directory / "history");
    const auto read = [&] {
        std::ifstream file{stored};
        return std::string{std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{}};
    };
    std::ofstream{stored} << "date,account,symbol,type,units,amount\n"
                             "2025-01-05,Brokerage,AAA,BUY,1,-90.00\n"
                             "2026-01-10,Brokerage,AAA,BUY,2,-200.00\n"
                             "2026-01-20,Brokerage,WRONG,BUY,3,-300.00\n"
                             "2026-01-15,Plan,FUND,TRANSFER,1,50.00\n";
    std::ofstream{fetched} << "date,account,symbol,type,units,amount,description\n"
                              "2026-01-10,Brokerage,AAA,BUY,2,-200.00,\"Bought, reinvested\"\n"
                              "2026-01-21,Brokerage,BBB,BUY,3,-300.00,Corrected\n";
    const std::string expected = "date,account,symbol,type,units,amount,description\n"
                                 "2026-01-21,Brokerage,BBB,BUY,3,-300.00,Corrected\n"
                                 "2026-01-15,Plan,FUND,TRANSFER,1,50.00,\n"
                                 "2026-01-10,Brokerage,AAA,BUY,2,-200.00,\"Bought, reinvested\"\n"
                                 "2025-01-05,Brokerage,AAA,BUY,1,-90.00,\n";
    const std::string merged = take(pf_merge_transactions(directory.string().c_str(), fetched.string().c_str()));
    CHECK(contains(merged, R"("kept":2,"fetched":2,"first":"2025-01-05","symbols":["AAA","BBB","FUND"])"));
    CHECK(read() == expected);

    take(pf_merge_transactions(directory.string().c_str(), fetched.string().c_str()));
    CHECK(read() == expected);

    std::ofstream{fetched} << "date,account,symbol,type,units,amount,description\n";
    take(pf_merge_transactions(directory.string().c_str(), fetched.string().c_str()));
    CHECK(read() == expected);

    std::ofstream{fetched} << "date,account,symbol,type,units,amount\nnot a date,Brokerage,AAA,BUY,1,-1\n";
    CHECK(contains(take(pf_merge_transactions(directory.string().c_str(), fetched.string().c_str())), R"("ok":false)"));
    CHECK(read() == expected);
}

TEST_CASE("a holding with no price near a week is held at its nearest traded price, not dropped") {
    const std::filesystem::path directory = copy_samples();
    std::filesystem::create_directories(directory / "history");
    {
        std::ofstream file{directory / "history" / "transactions.csv"};
        file << "date,account,symbol,type,units,amount\n2026-01-28,Brokerage,OLD,SELL,-4,100.00\n";
    }
    CHECK(contains(take(pf_build_estimates(directory.string().c_str(), "2025-10-01")), "OLD has no price near some weeks"));
    std::ifstream file{directory / "estimates" / "2025-10-03.csv"};
    const std::string early{std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{}};
    CHECK(contains(early, "Brokerage,OLD,OLD,Uncategorized,4.0000,25.0000"));
}

TEST_CASE("estimates follow renames, use signed units and price from the owner's own trades") {
    const std::filesystem::path directory = copy_samples();
    std::filesystem::create_directories(directory / "history");
    {
        std::ofstream file{directory / "securities.csv"};
        file << "symbol,category,note,formerly,import_symbol\n"
                "AAB,U.S. Growth,,AAA,\n"
                "FUND,International Equity,,,X9\n";
    }
    {
        std::ofstream file{directory / "snapshots" / "2026-02-01.csv"};
        file << "account,symbol,name,category,shares,price,value,note\n"
                "Brokerage,AAB,Alpha Corp,U.S. Growth,12,110.00,,\n"
                "Brokerage,CASH,Cash,Cash & Substitutes,,,300.00,\n"
                "Plan,FUND,Plan Fund,International Equity,50,22.00,,\n";
    }
    {
        std::ofstream file{directory / "history" / "transactions.csv"};
        file << "date,account,symbol,type,units,amount\n"
                "2026-01-20,Brokerage,AAB,BUY,2,-220.00\n"
                "2026-01-20,Brokerage,BBB,EXCHANGEOUT,-5,-100.00\n"
                "2026-01-27,Plan,X9,TRANSFER,10,210.00\n"
                "2026-01-13,Plan,X9,TRANSFER,10,200.00\n"
                "2026-01-13,Plan,X9,FEE,-0.5,-10.00\n";
    }
    const std::string built = take(pf_build_estimates(directory.string().c_str(), "2026-01-05"));
    CHECK(contains(built, R"("symbol":"CASH","held":"500.00","rebuilt":"620.00")"));
    CHECK_FALSE(contains(built, R"("symbol":"FUND")"));
    CHECK_FALSE(contains(built, R"("symbol":"AAB")"));
    CHECK_FALSE(contains(built, R"("symbol":"AAA")"));
    CHECK_FALSE(contains(built, R"("symbol":"BBB")"));

    const auto read = [&](const char* name) {
        std::ifstream file{directory / "estimates" / name};
        return std::string{std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{}};
    };
    const std::string mid = read("2026-01-16.csv");
    CHECK(contains(mid, "Brokerage,AAB,Alpha Corp,U.S. Growth,10.0000"));
    CHECK(contains(mid, "Brokerage,BBB,Beta Corp,International Equity,5.0000,20.0000"));
    CHECK(contains(mid, "Brokerage,CASH,Cash,Cash & Substitutes,,,620.00"));
    CHECK(contains(mid, "Plan,FUND,Plan Fund,International Equity,40.0000,20.0000"));
    const std::string early = read("2026-01-09.csv");
    CHECK(contains(early, "Plan,FUND,Plan Fund,International Equity,30.5000,20.0000"));
    CHECK_FALSE(contains(early, "Plan,CASH"));
}

TEST_CASE("plan codes, fund exchanges and cash sweeps are recognised without setup") {
    const std::filesystem::path directory = copy_samples();
    std::filesystem::create_directories(directory / "history");
    {
        std::ofstream file{directory / "snapshots" / "2026-02-01.csv"};
        file << "account,symbol,name,category,shares,price,value,note\n"
                "Brokerage,AAA,Alpha Corp,U.S. Growth,12,110.00,,\n"
                "Brokerage,CASH,Cash,Cash & Substitutes,,,300.00,\n"
                "Plan,FUND,Plan Fund,International Equity,50,22.00,,\n"
                "Plan,OTHR,Other Fund,U.S. Growth,10,5.00,,\n";
    }
    {
        std::ofstream file{directory / "history" / "transactions.csv"};
        file << "date,account,symbol,type,units,amount\n"
                "2026-01-30,Plan,Q7,TRANSFER,10,220.50\n"
                "2026-01-29,Plan,Q7,FEE,-0.5,-11.00\n"
                "2026-01-28,Plan,Q7,FEE,-0.014,-0.50\n"
                "2026-01-28,Plan,Q7,FEE,0.014,0.50\n"
                "2026-01-20,Plan,Q7,EXCHANGEIN,40.5,810.00\n"
                "2026-01-20,Plan,OLD1,EXCHANGEOUT,-81,-810.00\n"
                "2026-01-09,Plan,OLD1,TRANSFER,10,100.00\n"
                "2026-01-22,Brokerage,SWEEP,BUY,150,-150.00\n"
                "2026-01-22,Brokerage,,CONTRIBUTION,,150.00\n";
    }
    {
        std::ofstream file{directory / "history" / "prices.csv"};
        file << "symbol,date,price\nAAA,2026-01-16,104.00\nAAA,2026-01-23,108.00\n";
    }
    const std::string path = directory.string();
    const std::string built = take(pf_build_estimates(path.c_str(), "2026-01-05"));
    CHECK(contains(built, "Q7 in the transactions is FUND"));
    CHECK(contains(built, "OLD1 was exchanged into FUND on 2026-01-20"));
    CHECK(contains(built, "SWEEP only ever trades at exactly $1.00"));
    CHECK_FALSE(contains(built, R"("symbol":"FUND","held")"));
    CHECK_FALSE(contains(built, "OTHR in the transactions"));

    const auto read = [&](const char* name) {
        std::ifstream file{directory / name};
        return std::string{std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{}};
    };
    CHECK(contains(read("securities.csv"), "FUND,International Equity,,,Q7"));
    const std::string after = read("estimates/2026-01-23.csv");
    CHECK(contains(after, "Plan,FUND,Plan Fund,International Equity,40.5000,20.0000"));
    CHECK(contains(after, "Plan,OTHR,Other Fund,U.S. Growth,10.0000,5.0000"));
    CHECK_FALSE(contains(after, "SWEEP"));
    CHECK_FALSE(contains(after, "OLD1"));
    const std::string before = read("estimates/2026-01-16.csv");
    CHECK(contains(before, "Plan,OLD1,OLD1,International Equity,81.0000,10.0000"));
    CHECK_FALSE(contains(before, "Plan,FUND"));
    CHECK_FALSE(contains(before, "Uncategorized"));

    const std::string again = take(pf_build_estimates(path.c_str(), "2026-01-05"));
    CHECK_FALSE(contains(again, "Q7 in the transactions is FUND"));
    CHECK(contains(read("estimates/2026-01-23.csv"), "Plan,FUND,Plan Fund,International Equity,40.5000"));
    CHECK(contains(take(pf_overview(path.c_str(), "", "")), "Your transactions reproduce every earlier snapshot"));
}

TEST_CASE("a code is not matched when its prices or units do not fit a holding") {
    const std::filesystem::path directory = copy_samples();
    std::filesystem::create_directories(directory / "history");
    {
        std::ofstream file{directory / "snapshots" / "2026-02-01.csv"};
        file << "account,symbol,name,category,shares,price,value,note\n"
                "Plan,FUND,Plan Fund,International Equity,50,22.00,,\n";
    }
    {
        std::ofstream file{directory / "history" / "transactions.csv"};
        file << "date,account,symbol,type,units,amount\n"
                "2026-01-30,Plan,WRONGPRICE,TRANSFER,10,300.00\n"
                "2026-01-30,Plan,TOOMANY,TRANSFER,60,1320.00\n";
    }
    const std::string built = take(pf_build_estimates(directory.string().c_str(), "2026-01-05"));
    CHECK_FALSE(contains(built, "in the transactions is FUND"));
}

TEST_CASE("a ticker change is recognised at import and keeps its label and history") {
    const std::filesystem::path directory = copy_samples();
    const std::filesystem::path positions = directory / "new-positions.csv";
    {
        std::ofstream file{positions};
        file << "date,account,symbol,description,shares,price,value,cost_basis\n"
                "2026-03-01,Brokerage,AAB,Alpha Corp New,12,111.00,,\n"
                "2026-03-01,Brokerage,CCC,Gamma Corp,1,50.00,,\n"
                "2026-03-01,Brokerage,CASH,Cash,,,300.00,\n";
    }
    const std::string path = directory.string();
    const std::string result = take(pf_import(path.c_str(), positions.string().c_str()));
    CHECK(contains(result, R"("renamed":["AAA is now AAB"])"));
    CHECK(contains(result, R"("added_securities":[])"));
    const std::string overview = take(pf_overview(path.c_str(), "", ""));
    CHECK(contains(overview, R"("symbol":"AAB","name":"Alpha Corp New","category":"U.S. Growth")"));
    CHECK(contains(overview, R"("symbol":"AAB","event":"price change")"));
    CHECK_FALSE(contains(overview, R"("event":"sold")"));
}

TEST_CASE("a sale and an unrelated purchase are not mistaken for a ticker change") {
    const std::filesystem::path directory = copy_samples();
    const std::filesystem::path positions = directory / "new-positions.csv";
    {
        std::ofstream file{positions};
        file << "date,account,symbol,description,shares,price,value,cost_basis\n"
                "2026-03-01,Brokerage,ZZZ,Zed Corp,12,150.00,,\n"
                "2026-03-01,Brokerage,YYY,Why Corp,1,50.00,,\n"
                "2026-03-01,Brokerage,CCC,Gamma Corp,1,50.00,,\n";
    }
    const std::string result = take(pf_import(directory.string().c_str(), positions.string().c_str()));
    CHECK(contains(result, R"("renamed":[])"));
    CHECK(contains(result, R"("added_securities":["ZZZ","YYY"])"));
}

TEST_CASE("deposits and dividends in the transaction history give an exact split") {
    const std::filesystem::path directory = copy_samples();
    std::filesystem::create_directories(directory / "history");
    {
        std::ofstream file{directory / "history" / "transactions.csv"};
        file << "date,account,symbol,type,units,amount\n"
                "2025-12-20,Brokerage,,TRANSFER,,50.00\n"
                "2026-01-10,Brokerage,SWEEP,TRANSFER,0,400.00\n"
                "2026-01-12,Brokerage,,TRANSFER,,-100.00\n"
                "2026-01-12,Plan,,TRANSFER,,100.00\n"
                "2026-01-15,Brokerage,AAA,DIVIDEND,0,20.00\n"
                "2026-01-15,Brokerage,AAA,BUY,0.2,-20.00\n"
                "2026-01-20,Plan,FUND,DIVIDEND,1,25.00\n"
                "2026-01-25,Brokerage,,INTEREST,,5.00\n"
                "2026-01-26,Brokerage,AAA,FEE,,-3.00\n"
                "2026-01-27,Elsewhere,,TRANSFER,,999.00\n"
                "2026-02-01,Plan,,CONTRIBUTION,,70.00\n";
    }
    const std::string path = directory.string();
    const std::string history = take(pf_history(path.c_str(), 0, ""));
    CHECK(contains(history, R"("contributed":[0,47000],"earned":[0,-30000],"unclassified":[0,0])"));
    CHECK(contains(history, R"("income":[0,5000],"price":[0,-35000])"));
    CHECK(contains(history, R"("exact_flows":true)"));
    CHECK(contains(history, R"("average_invested":288387,"dollar_return":-1040,)"));
    CHECK(contains(history, R"({"label":"Brokerage","contributed":[0,30000],"income":[0,2500]})"));
    CHECK(contains(history, R"({"label":"Plan","contributed":[0,17000],"income":[0,2500]})"));

    const std::string monthly = take(pf_contributions(path.c_str()));
    CHECK(contains(monthly, R"("months":["2025-12","2026-01","2026-02"])"));
    CHECK(contains(monthly, R"({"label":"Brokerage","values":[5000,30000,0]})"));
    CHECK(contains(monthly, R"({"label":"Plan","values":[0,10000,7000]})"));
    CHECK(contains(monthly, R"("income":[0,5000,0])"));
    CHECK_FALSE(contains(monthly, "Elsewhere"));

    const std::string none = take(pf_contributions(copy_samples().string().c_str()));
    CHECK(contains(none, R"("months":[],"accounts":[],"income":[])"));
}
