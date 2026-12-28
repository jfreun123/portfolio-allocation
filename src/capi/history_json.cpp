#include "capi/history_json.hpp"

#include "capi/json.hpp"
#include "core/date.hpp"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <format>
#include <optional>
#include <string_view>
#include <utility>

namespace portfolio::capi {

namespace {

void write_swing(Json& json, const app::SwingShare& share) {
    json.begin_object();
    json.member("category", share.category);
    json.member("label", share.label);
    json.member_number("money", share.money_bp);
    json.member_number("swing", share.swing_bp);
    json.end_object();
}

void write_gain(Json& json, const app::GainRow& row) {
    using Rate = std::optional<std::int64_t>;
    json.begin_object();
    json.member("label", row.label);
    json.member_number("value", row.value.cents);
    write_amounts(json, "gain", row.gain);
    write_list(json, "has_rate", row.rate_bp, [](Json& to, const Rate& rate) { to.boolean(rate.has_value()); });
    write_list(json, "rate", row.rate_bp, [](Json& to, const Rate& rate) { to.number(rate.value_or(0)); });
    json.end_object();
}

void write_benchmark(Json& json, const app::Benchmark& benchmark) {
    json.begin_object();
    json.member("symbol", benchmark.symbol);
    json.member("name", benchmark.name);
    json.member_number("fund_return", benchmark.return_bp);
    json.member_number("dollar_return", benchmark.dollar_return_bp);
    write_amounts(json, "values", benchmark.values);
    json.end_object();
}

void write_risk(Json& json, const app::RiskReport& risk) {
    json.begin_object();
    json.member_count("weeks", risk.weeks);
    json.member_count("fewest_weeks", app::fewest_risk_weeks);
    json.member_number("risk_free", risk.risk_free_bp);
    write_list(json, "rows", risk.rows, [](Json& to, const app::RiskRow& row) {
        to.begin_object();
        to.member("symbol", row.symbol);
        to.member("name", row.name);
        to.member_number("volatility", row.volatility_bp);
        to.member_number("sharpe", row.sharpe);
        to.member_boolean("has_sortino", row.sortino.has_value());
        to.member_number("sortino", row.sortino.value_or(0));
        to.member_number("worst_drop", row.worst_drop_bp);
        to.member_number("beta", row.beta);
        to.end_object();
    });
    json.end_object();
}

void write_dimension(Json& json, const app::Dimension& dimension) {
    json.begin_object();
    json.member("name", dimension.name);
    write_list(json, "series", dimension.series, [](Json& to, const app::LabelledValues& row) {
        to.begin_object();
        to.member("label", row.label);
        write_amounts(to, "values", row.values);
        to.end_object();
    });
    json.end_object();
}

}

std::string contributions_json(const app::Contributions& contributions) {
    Json json;
    json.begin_object();
    json.member_boolean("ok", true);
    write_list(json, "months", contributions.months, [](Json& to, std::chrono::year_month month) {
        to.string(std::format("{:04}-{:02}", int{month.year()}, unsigned{month.month()}));
    });
    write_list(json, "accounts", contributions.accounts, [](Json& to, const app::AccountDeposits& row) {
        to.begin_object();
        to.member("label", row.account);
        write_amounts(to, "values", row.deposits);
        to.end_object();
    });
    write_amounts(json, "income", contributions.income);
    json.end_object();
    return json.text();
}

std::string swings_json(const app::SwingReport& report) {
    Json json;
    json.begin_object();
    json.member_boolean("ok", true);
    json.member_count("weeks", report.weeks);
    write_list(json, "labels", report.labels, write_swing);
    write_list(json, "holdings", report.holdings, write_swing);
    json.end_object();
    return json.text();
}

std::string gains_json(const app::GainReport& report) {
    Json json;
    json.begin_object();
    json.member_boolean("ok", true);
    json.member("to", report.periods.empty() ? "" : format_date(report.to));
    write_list(json, "periods", report.periods, [](Json& to, const app::GainPeriod& period) {
        to.begin_object();
        to.member("name", period.name);
        to.member("from", format_date(period.from));
        to.end_object();
    });
    write_list(json, "accounts", report.accounts, write_gain);
    write_list(json, "labels", report.labels, write_gain);
    write_list(json, "holdings", report.holdings, [](Json& to, const app::HoldingGain& holding) {
        to.begin_object();
        to.member("account", holding.account);
        to.member("category", holding.category);
        to.key("row");
        write_gain(to, holding.row);
        to.end_object();
    });
    json.key("total");
    write_gain(json, report.total);
    json.end_object();
    return json.text();
}

std::string estimates_json(const app::EstimateResult& result) {
    Json json;
    json.begin_object();
    json.member_boolean("ok", true);
    json.member_count("weeks", result.weeks);
    json.member("first", result.first);
    json.member("last", result.last);
    json.member_count("transactions", result.transactions);
    write_strings(json, "notes", result.notes);
    json.key("mismatches");
    json.begin_array();
    for (const app::ShareMismatch& mismatch : result.mismatches) {
        json.begin_object();
        json.member("date", mismatch.date);
        json.member("account", mismatch.account);
        json.member("symbol", mismatch.symbol);
        json.member("held", mismatch.held);
        json.member("rebuilt", mismatch.rebuilt);
        json.end_object();
    }
    json.end_array();
    json.end_object();
    return json.text();
}

std::string merged_json(const app::MergeResult& merged) {
    Json json;
    json.begin_object();
    json.member_boolean("ok", true);
    json.member_count("kept", merged.kept);
    json.member_count("fetched", merged.fetched);
    json.member("first", merged.first ? format_date(*merged.first) : "");
    write_strings(json, "symbols", merged.symbols);
    json.end_object();
    return json.text();
}

std::string years_json(const app::YearReview& review) {
    Json json;
    json.begin_object();
    json.member_boolean("ok", true);
    json.member("account", review.account);
    json.member("broker", review.broker);
    write_strings(json, "accounts", review.accounts);
    json.key("rows");
    json.begin_array();
    for (const app::YearRow& row : review.rows) {
        json.begin_object();
        json.member_number("year", row.year);
        json.member("filled_through", row.filled_through ? format_date(*row.filled_through) : "");
        const std::pair<std::string_view, const app::YearFigure*> figures[] = {
            {"income", &row.income},           {"expenses", &row.expenses}, {"contribution", &row.contribution},
            {"performance", &row.performance_bp}, {"outside", &row.outside},   {"net_worth", &row.net_worth}};
        for (const auto& [name, figure] : figures) {
            json.key(name);
            json.begin_object();
            write_optional(json, "typed", figure->typed);
            write_optional(json, "filled", figure->filled);
            json.end_object();
        }
        write_optional(json, "change", row.change);
        write_optional(json, "change_rate", row.change_bp);
        json.member("notes", row.notes);
        json.end_object();
    }
    json.end_array();
    json.end_object();
    return json.text();
}

std::string performance_json(const app::Performance& found) {
    Json json;
    json.begin_object();
    json.member_boolean("ok", true);
    write_list(json, "dates", found.dates, [](Json& to, const app::TimelineDate& point) { to.string(format_date(point.date)); });
    write_list(json, "estimated", found.dates, [](Json& to, const app::TimelineDate& point) { to.boolean(point.is_estimated); });
    write_amounts(json, "total", found.total);
    write_amounts(json, "contributed", found.contributed);
    json.key("earned");
    json.begin_array();
    for (std::size_t index = 0; index < found.dates.size(); ++index) {
        json.number(found.earned(index).cents);
    }
    json.end_array();
    write_amounts(json, "unclassified", found.unclassified);
    write_list(json, "period_return", found.period_return, [](Json& to, double rate) { to.number(std::llround(rate * 10'000)); });
    write_list(json, "cumulative_return", found.growth, [](Json& to, double growth) { to.number(std::llround((growth - 1.0) * 10'000)); });
    write_amounts(json, "income", found.income);
    write_amounts(json, "price", found.price);
    json.member_number("average_invested", std::llround(found.average_invested));
    json.member_number("dollar_return", found.dollar_return_bp);
    json.member_boolean("exact_flows", found.has_exact_flows);
    write_list(json, "benchmarks", found.benchmarks, write_benchmark);
    json.key("risk");
    write_risk(json, found.risk);
    write_list(json, "account_flows", found.accounts, [](Json& to, const app::AccountFlows& row) {
        to.begin_object();
        to.member("label", row.account);
        write_amounts(to, "contributed", row.contributed);
        write_amounts(to, "income", row.income);
        to.end_object();
    });
    write_list(json, "dimensions", found.dimensions, write_dimension);
    json.end_object();
    return json.text();
}

}
