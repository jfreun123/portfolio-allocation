#include "portfolio_c.h"

#include "app/audit.hpp"
#include "app/benchmark.hpp"
#include "app/life.hpp"
#include "app/years.hpp"
#include "app/history.hpp"
#include "app/estimate.hpp"
#include "app/service.hpp"
#include "capi/json.hpp"
#include "core/csv.hpp"
#include "core/date.hpp"
#include "core/money.hpp"
#include "oop/allocation.hpp"
#include "oop/import.hpp"
#include "oop/loader.hpp"
#include "oop/reconcile.hpp"

#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <format>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace portfolio;
using capi::Json;

char* duplicate(const std::string& text) {
    void* memory = std::malloc(text.size() + 1);
    if (memory == nullptr) {
        return nullptr;
    }
    std::memcpy(memory, text.c_str(), text.size() + 1);
    return static_cast<char*>(memory);
}

char* failure(std::string_view message) {
    Json json;
    json.begin_object();
    json.member_boolean("ok", false);
    json.member("error", message);
    json.end_object();
    return duplicate(json.text());
}

std::string_view or_empty(const char* text) {
    return text != nullptr ? std::string_view{text} : std::string_view{};
}

void write_slices(Json& json, std::string_view name, const std::vector<oop::Slice>& slices) {
    json.key(name);
    json.begin_array();
    for (const oop::Slice& slice : slices) {
        json.begin_object();
        json.member("label", slice.label);
        json.member_number("value", slice.value.cents);
        json.end_object();
    }
    json.end_array();
}

void write_accounts(Json& json, const oop::Portfolio& portfolio) {
    json.key("accounts");
    json.begin_array();
    for (const oop::Account& account : portfolio.accounts()) {
        json.begin_object();
        json.member("name", account.name());
        json.member("broker", account.broker());
        json.member("tax_type", to_string(account.tax_type()));
        json.member_number("value", account.value().cents);
        json.key("holdings");
        json.begin_array();
        for (const std::unique_ptr<oop::Holding>& holding : account.holdings()) {
            json.begin_object();
            json.member("symbol", holding->symbol());
            json.member("name", holding->name());
            json.member("category", holding->category());
            json.member("shares", holding->shares() ? format_quantity(*holding->shares()) : "");
            json.member("price", holding->price() ? format_price(*holding->price()) : "");
            json.member_number("value", holding->value().cents);
            json.key("cost_basis");
            if (holding->cost_basis()) {
                json.number(holding->cost_basis()->cents);
            } else {
                json.null();
            }
            json.member("note", holding->note());
            json.end_object();
        }
        json.end_array();
        json.end_object();
    }
    json.end_array();
}

std::string shares_change(const oop::Change& change) {
    if (!change.old_shares || !change.new_shares) {
        return "";
    }
    const std::int64_t moved = change.new_shares->ten_thousandths - change.old_shares->ten_thousandths;
    if (moved == 0) {
        return "no change";
    }
    const std::string_view sign = moved > 0 ? "+" : "-";
    return std::string{sign} + format_quantity(Quantity{moved > 0 ? moved : -moved});
}

std::string price_change(const oop::Change& change) {
    if (!change.old_price || !change.new_price) {
        return "";
    }
    const std::int64_t before = change.old_price->ten_thousandths;
    const std::int64_t moved = change.new_price->ten_thousandths - before;
    if (moved == 0) {
        return "no change";
    }
    const std::string_view sign = moved > 0 ? "+" : "-";
    const std::string amount = format_price(Price{moved > 0 ? moved : -moved});
    if (before == 0) {
        return std::string{sign} + amount;
    }
    const double percent = 100.0 * moved / before;
    return std::format("{}{} ({:+.1f}%)", sign, amount, percent);
}

const oop::Holding* find_holding(const oop::Portfolio& portfolio, std::string_view symbol) {
    for (const oop::Account& account : portfolio.accounts()) {
        const oop::Holding* holding = account.find(symbol);
        if (holding != nullptr) {
            return holding;
        }
    }
    return nullptr;
}

void write_comparison(Json& json, const app::Comparison& comparison, const oop::Portfolio& now,
                      const oop::Portfolio* then, const oop::CategoryScheme& scheme, bool reviewable) {
    const oop::PortfolioDiff& changes = comparison.changes;
    const oop::ReconcileReport& report = comparison.report;

    const app::EventTotals totals = app::event_totals(comparison);
    const Money bought = totals.bought;
    const Money sold = totals.sold;
    const Money dividends = totals.dividends;
    const Money price = totals.price;
    const Money cash = totals.cash;
    const Money other = totals.other;

    json.key("diff");
    json.begin_object();
    json.member("from", format_date(changes.from));
    json.member("to", format_date(changes.to));
    json.member_number("old_total", changes.old_total.cents);
    json.member_number("new_total", changes.new_total.cents);
    json.member_number("bought", bought.cents);
    json.member_number("sold", sold.cents);
    json.member_number("dividends", dividends.cents);
    json.member_number("price", price.cents);
    json.member_number("cash", cash.cents);
    json.member_number("other", other.cents);
    json.key("allocation");
    json.begin_array();
    if (then != nullptr) {
        const std::vector<oop::Slice> before = oop::by_category(*then, scheme);
        const std::vector<oop::Slice> after = oop::by_category(now, scheme);
        for (std::size_t i = 0; i < after.size() && i < before.size(); ++i) {
            json.begin_object();
            json.member("label", after[i].label);
            json.member_number("old_value", before[i].value.cents);
            json.member_number("new_value", after[i].value.cents);
            json.end_object();
        }
    }
    json.end_array();
    json.end_object();

    json.key("reconcile");
    json.begin_object();
    json.member_boolean("reconciled", report.reconciled());
    json.member_number("open_items", report.open_items + report.unmatched.size());
    json.member_number("outstanding", report.outstanding.cents);
    json.member_number("total_items", report.items.size());
    json.member_boolean("reviewable", reviewable);
    json.key("items");
    json.begin_array();
    for (const oop::ReviewItem& item : report.items) {
        const oop::Change& change = item.total;
        json.begin_object();
        json.member("account", item.parts.size() == 1 ? change.account
                                                      : std::format("{} accounts", item.parts.size()));
        json.member("symbol", item.symbol);
        json.member("event", oop::to_string(item.event));
        json.member("suggested", oop::to_string(item.suggested));
        json.member_boolean("reviewed", item.reviewed);
        json.member("note", item.note);
        const oop::Holding* holding = find_holding(now, item.symbol);
        if (holding == nullptr && then != nullptr) {
            holding = find_holding(*then, item.symbol);
        }
        json.member("name", holding != nullptr ? holding->name() : "");
        json.member("category", holding != nullptr ? holding->category() : "");
        json.member("summary", app::summarize(change));
        json.member("price_detail", app::describe_price(change));
        json.member("old_shares", change.old_shares ? format_quantity(*change.old_shares) : "");
        json.member("new_shares", change.new_shares ? format_quantity(*change.new_shares) : "");
        json.member("shares_change", shares_change(change));
        json.member("old_price", change.old_price ? format_price(*change.old_price) : "");
        json.member("new_price", change.new_price ? format_price(*change.new_price) : "");
        json.member("price_change", price_change(change));
        json.member_number("from_price", change.market_effect.cents);
        json.member_number("from_shares", change.activity_effect.cents);
        json.member_number("old_value", change.old_value.cents);
        json.member_number("new_value", change.new_value.cents);
        json.member_number("impact", item.impact.cents);
        json.key("parts");
        json.begin_array();
        for (std::size_t index : item.parts) {
            const oop::Change& part = changes.changes[index];
            json.begin_object();
            json.member("account", part.account);
            json.member("old_shares", part.old_shares ? format_quantity(*part.old_shares) : "");
            json.member("new_shares", part.new_shares ? format_quantity(*part.new_shares) : "");
            json.member("shares_change", shares_change(part));
            json.member_number("old_value", part.old_value.cents);
            json.member_number("new_value", part.new_value.cents);
            json.member_number("impact", (part.new_value - part.old_value).cents);
            json.end_object();
        }
        json.end_array();
        json.end_object();
    }
    json.end_array();
    json.key("unmatched");
    json.begin_array();
    for (const oop::Review& review : report.unmatched) {
        json.begin_object();
        json.member("account", review.account);
        json.member("symbol", review.symbol);
        json.member("event", oop::to_string(review.event));
        json.end_object();
    }
    json.end_array();
    json.end_object();
}

}

namespace {

void add_point(std::vector<std::string>& labels, std::vector<std::vector<std::int64_t>>& values,
               const std::string& label, std::size_t index, std::size_t count, Money value) {
    for (std::size_t i = 0; i < labels.size(); ++i) {
        if (labels[i] == label) {
            values[i][index] += value.cents;
            return;
        }
    }
    labels.push_back(label);
    values.push_back(std::vector<std::int64_t>(count, 0));
    values.back()[index] = value.cents;
}

struct Dimension {
    std::string name;
    std::vector<std::string> labels;
    std::vector<std::vector<std::int64_t>> values;
};

}

char* pf_contributions(const char* data_dir_text) {
    const std::filesystem::path data_dir{or_empty(data_dir_text)};
    Json json;
    json.begin_object();
    json.member_boolean("ok", true);
    std::vector<std::string> months;
    std::vector<std::string> accounts;
    std::vector<std::vector<std::int64_t>> deposits;
    std::vector<std::int64_t> income;
    if (app::has_history(data_dir)) {
        const auto money = app::money_history(data_dir);
        const auto scheme = oop::read_categories(data_dir);
        const auto dates = oop::list_snapshots(data_dir);
        if (!money) {
            return failure(money.error());
        }
        if (!scheme || !dates || dates->empty()) {
            return failure("there is no snapshot to match the transaction history to");
        }
        const auto latest = oop::read_snapshot(data_dir, *scheme, dates->back());
        if (!latest) {
            return failure(latest.error());
        }
        std::vector<app::MoneyMove> tracked;
        for (const app::MoneyMove& move : money->moves) {
            const oop::Account* account = latest->find_account(move.account);
            if (account != nullptr && !account->holdings().empty()) {
                tracked.push_back(move);
            }
        }
        if (!tracked.empty()) {
            Date first = tracked.front().date;
            Date last = tracked.front().date;
            for (const app::MoneyMove& move : tracked) {
                first = move.date < first ? move.date : first;
                last = last < move.date ? move.date : last;
            }
            for (std::chrono::year_month month{first.year(), first.month()};
                 month <= std::chrono::year_month{last.year(), last.month()}; month += std::chrono::months{1}) {
                const int year{month.year()};
                const unsigned number{month.month()};
                months.push_back(std::format("{:04}-{:02}", year, number));
            }
            for (const oop::Account& account : latest->accounts()) {
                for (const app::MoneyMove& move : tracked) {
                    if (move.account == account.name() && move.kind == app::MoveKind::Deposit &&
                        std::find(accounts.begin(), accounts.end(), account.name()) == accounts.end()) {
                        accounts.push_back(account.name());
                    }
                }
            }
            deposits.assign(accounts.size(), std::vector<std::int64_t>(months.size(), 0));
            income.assign(months.size(), 0);
            for (const app::MoneyMove& move : tracked) {
                const std::string month = format_date(move.date).substr(0, 7);
                const std::size_t slot = std::find(months.begin(), months.end(), month) - months.begin();
                if (move.kind == app::MoveKind::Income) {
                    income[slot] += move.amount.cents;
                    continue;
                }
                const std::size_t row = std::find(accounts.begin(), accounts.end(), move.account) - accounts.begin();
                deposits[row][slot] += move.amount.cents;
            }
        }
    }
    json.key("months");
    json.begin_array();
    for (const std::string& month : months) {
        json.string(month);
    }
    json.end_array();
    json.key("accounts");
    json.begin_array();
    for (std::size_t i = 0; i < accounts.size(); ++i) {
        json.begin_object();
        json.member("label", accounts[i]);
        json.key("values");
        json.begin_array();
        for (std::int64_t value : deposits[i]) {
            json.number(value);
        }
        json.end_array();
        json.end_object();
    }
    json.end_array();
    json.key("income");
    json.begin_array();
    for (std::int64_t value : income) {
        json.number(value);
    }
    json.end_array();
    json.end_object();
    return duplicate(json.text());
}

char* pf_merge_transactions(const char* data_dir_text, const char* fetched_path) {
    const auto merged = app::merge_transactions(or_empty(data_dir_text), or_empty(fetched_path));
    if (!merged) {
        return failure(merged.error());
    }
    Json json;
    json.begin_object();
    json.member_boolean("ok", true);
    json.member_number("kept", merged->kept);
    json.member_number("fetched", merged->fetched);
    json.member("first", merged->first ? format_date(*merged->first) : "");
    json.key("symbols");
    json.begin_array();
    for (const std::string& symbol : merged->symbols) {
        json.string(symbol);
    }
    json.end_array();
    json.end_object();
    return duplicate(json.text());
}

char* pf_swings(const char* data_dir_text, const char* from_text) {
    const std::filesystem::path data_dir{or_empty(data_dir_text)};
    const auto from = parse_date(or_empty(from_text));
    if (!from) {
        return failure(from.error());
    }
    app::SwingReport report;
    if (app::has_history(data_dir)) {
        auto found = app::swings(data_dir, *from);
        if (!found) {
            return failure(found.error());
        }
        report = std::move(*found);
    }
    Json json;
    json.begin_object();
    json.member_boolean("ok", true);
    json.member_number("weeks", static_cast<std::int64_t>(report.weeks));
    const std::pair<std::string_view, const std::vector<app::SwingShare>*> lists[] = {{"labels", &report.labels},
                                                                                     {"holdings", &report.holdings}};
    for (const auto& [name, shares] : lists) {
        json.key(name);
        json.begin_array();
        for (const app::SwingShare& share : *shares) {
            json.begin_object();
            json.member("category", share.category);
            json.member("label", share.label);
            json.member_number("money", share.money_bp);
            json.member_number("swing", share.swing_bp);
            json.end_object();
        }
        json.end_array();
    }
    json.end_object();
    return duplicate(json.text());
}

char* pf_gains(const char* data_dir_text) {
    const std::filesystem::path data_dir{or_empty(data_dir_text)};
    Json json;
    json.begin_object();
    json.member_boolean("ok", true);
    app::GainReport report;
    if (app::has_history(data_dir)) {
        auto found = app::gains(data_dir);
        if (!found) {
            return failure(found.error());
        }
        report = std::move(*found);
    }
    json.member("to", report.periods.empty() ? "" : format_date(report.to));
    json.key("periods");
    json.begin_array();
    for (const app::GainPeriod& period : report.periods) {
        json.begin_object();
        json.member("name", period.name);
        json.member("from", format_date(period.from));
        json.end_object();
    }
    json.end_array();
    const auto write_row = [&](const app::GainRow& row) {
        json.begin_object();
        json.member("label", row.label);
        json.member_number("value", row.value.cents);
        json.key("gain");
        json.begin_array();
        for (Money gain : row.gain) {
            json.number(gain.cents);
        }
        json.end_array();
        json.key("has_rate");
        json.begin_array();
        for (const std::optional<std::int64_t>& rate : row.rate_bp) {
            json.boolean(rate.has_value());
        }
        json.end_array();
        json.key("rate");
        json.begin_array();
        for (const std::optional<std::int64_t>& rate : row.rate_bp) {
            json.number(rate.value_or(0));
        }
        json.end_array();
        json.end_object();
    };
    json.key("accounts");
    json.begin_array();
    for (const app::GainRow& row : report.accounts) {
        write_row(row);
    }
    json.end_array();
    json.key("labels");
    json.begin_array();
    for (const app::GainRow& row : report.labels) {
        write_row(row);
    }
    json.end_array();
    json.key("holdings");
    json.begin_array();
    for (const app::HoldingGain& holding : report.holdings) {
        json.begin_object();
        json.member("account", holding.account);
        json.member("category", holding.category);
        json.key("row");
        write_row(holding.row);
        json.end_object();
    }
    json.end_array();
    json.key("total");
    write_row(report.total);
    json.end_object();
    return duplicate(json.text());
}

char* pf_build_estimates(const char* data_dir_text, const char* start_text) {
    const auto start = parse_date(or_empty(start_text));
    if (!start) {
        return failure(start.error());
    }
    const auto result = app::build_estimates(std::filesystem::path{or_empty(data_dir_text)}, *start);
    if (!result) {
        return failure(result.error());
    }
    Json json;
    json.begin_object();
    json.member_boolean("ok", true);
    json.member_number("weeks", result->weeks);
    json.member("first", result->first);
    json.member("last", result->last);
    json.member_number("transactions", result->transactions);
    json.key("notes");
    json.begin_array();
    for (const std::string& note : result->notes) {
        json.string(note);
    }
    json.end_array();
    json.key("mismatches");
    json.begin_array();
    for (const app::ShareMismatch& mismatch : result->mismatches) {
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
    return duplicate(json.text());
}

char* pf_history(const char* data_dir_text, int include_estimates, const char* from_text) {
    const std::filesystem::path data_dir{or_empty(data_dir_text)};
    const auto real_dates = oop::list_snapshots(data_dir);
    if (!real_dates) {
        return failure(real_dates.error());
    }
    const auto scheme = oop::read_categories(data_dir);
    if (!scheme) {
        return failure(scheme.error());
    }
    std::vector<std::pair<Date, bool>> timeline;
    for (Date date : *real_dates) {
        timeline.emplace_back(date, false);
    }
    if (include_estimates != 0) {
        const auto estimated = oop::list_snapshots(data_dir, "estimates");
        if (estimated) {
            for (Date date : *estimated) {
                bool is_real = false;
                for (Date real : *real_dates) {
                    is_real = is_real || real == date;
                }
                if (!is_real) {
                    timeline.emplace_back(date, true);
                }
            }
        }
    }
    std::sort(timeline.begin(), timeline.end());
    std::optional<oop::Portfolio> opening;
    const std::string_view from_date = or_empty(from_text);
    if (!from_date.empty()) {
        const auto from = parse_date(from_date);
        if (!from) {
            return failure(from.error());
        }
        if (timeline.empty() || !(*from < timeline.back().first)) {
            return failure("The period has to start before the latest snapshot.");
        }
        const Date opening_date = *from;
        std::erase_if(timeline, [opening_date](const std::pair<Date, bool>& point) { return point.first < opening_date; });
        if (timeline.front().first != *from) {
            auto rebuilt = app::portfolio_on(data_dir, *from);
            if (!rebuilt) {
                return failure(rebuilt.error());
            }
            opening = std::move(*rebuilt);
            timeline.insert(timeline.begin(), {*from, true});
        }
    }
    std::vector<Date> merged;
    for (const auto& [date, estimated] : timeline) {
        merged.push_back(date);
    }
    const std::vector<Date>* dates = &merged;

    std::vector<oop::Rename> renames;
    if (std::filesystem::exists(data_dir / "securities.csv")) {
        const auto securities = oop::read_securities(data_dir);
        if (securities) {
            renames = oop::renames_from(*securities);
        }
    }

    std::vector<oop::Portfolio> loaded;
    std::vector<std::int64_t> totals;
    Dimension dimensions[] = {{"Label", {}, {}}, {"Group", {}, {}}, {"Account", {}, {}}, {"Tax treatment", {}, {}}};
    for (std::size_t index = 0; index < dates->size(); ++index) {
        auto portfolio = index == 0 && opening
                             ? std::expected<oop::Portfolio, std::string>{std::move(*opening)}
                             : oop::read_snapshot(data_dir, *scheme, (*dates)[index],
                                                  timeline[index].second ? "estimates" : "snapshots");
        if (!portfolio) {
            return failure(portfolio.error());
        }
        totals.push_back(portfolio->value().cents);
        const std::vector<oop::Slice> slices[] = {oop::by_category(*portfolio, *scheme),
                                                  oop::by_group(*portfolio, *scheme),
                                                  oop::by_account(*portfolio), oop::by_tax_type(*portfolio)};
        for (std::size_t d = 0; d < 4; ++d) {
            for (const oop::Slice& slice : slices[d]) {
                add_point(dimensions[d].labels, dimensions[d].values, slice.label, index, dates->size(),
                          slice.value);
            }
        }
        loaded.push_back(std::move(*portfolio));
    }

    app::MoneyHistory money;
    if (app::has_history(data_dir)) {
        const auto read = app::money_history(data_dir);
        if (read) {
            money = *read;
        }
    }
    std::vector<std::int64_t> contributed(dates->size(), 0);
    std::vector<std::int64_t> earned(dates->size(), 0);
    std::vector<std::int64_t> unclassified(dates->size(), 0);
    std::vector<std::int64_t> period_return(dates->size(), 0);
    std::vector<std::int64_t> cumulative_return(dates->size(), 0);
    std::vector<std::int64_t> income(dates->size(), 0);
    std::vector<std::int64_t> price(dates->size(), 0);
    std::vector<std::string> flow_accounts;
    std::vector<std::vector<std::int64_t>> account_deposits;
    std::vector<std::vector<std::int64_t>> account_income;
    bool is_exact = false;
    double growth = 1.0;
    std::vector<double> growth_on(dates->size(), 1.0);
    double weighted_deposits = 0.0;
    std::vector<app::Deposit> deposits;
    const double span_days =
        dates->empty() ? 0.0
                       : static_cast<double>(
                             (std::chrono::sys_days{dates->back()} - std::chrono::sys_days{dates->front()}).count());
    const auto days_remaining = [&](Date date) {
        return static_cast<double>((std::chrono::sys_days{dates->back()} - std::chrono::sys_days{date}).count());
    };
    for (std::size_t index = 1; index < dates->size(); ++index) {
        const bool is_covered = money.first && (timeline[index - 1].second || !((*dates)[index - 1] < *money.first));
        if (is_covered) {
            is_exact = true;
            for (const app::MoneyMove& move : money.moves) {
                const oop::Account* account = loaded.back().find_account(move.account);
                const bool in_period = (*dates)[index - 1] < move.date && !((*dates)[index] < move.date);
                if (!in_period || account == nullptr || account->holdings().empty()) {
                    continue;
                }
                std::size_t row = std::find(flow_accounts.begin(), flow_accounts.end(), move.account) -
                                  flow_accounts.begin();
                if (row == flow_accounts.size()) {
                    flow_accounts.push_back(move.account);
                    account_deposits.push_back(std::vector<std::int64_t>(dates->size(), 0));
                    account_income.push_back(std::vector<std::int64_t>(dates->size(), 0));
                }
                if (move.kind == app::MoveKind::Deposit) {
                    weighted_deposits += span_days > 0 ? move.amount.cents * days_remaining(move.date) / span_days : 0;
                    deposits.push_back(app::Deposit{move.date, move.amount});
                    contributed[index] += move.amount.cents;
                    account_deposits[row][index] += move.amount.cents;
                } else {
                    income[index] += move.amount.cents;
                    account_income[row][index] += move.amount.cents;
                }
            }
            price[index] = totals[index] - totals[index - 1] - contributed[index] - income[index];
            earned[index] = income[index] + price[index];
            const double base = totals[index - 1] + contributed[index] / 2.0;
            const double rate = base > 0 ? earned[index] / base : 0.0;
            growth *= 1.0 + rate;
            period_return[index] = std::llround(rate * 10'000);
            growth_on[index] = growth;
            cumulative_return[index] = std::llround((growth - 1.0) * 10'000);
            continue;
        }
        std::vector<oop::Review> reviews;
        if (!timeline[index].second && !timeline[index - 1].second) {
            const auto stored = oop::read_reviews(data_dir, (*dates)[index]);
            if (stored) {
                reviews = *stored;
            }
        }
        const app::Comparison comparison = app::compare_loaded(loaded[index - 1], loaded[index], renames, reviews);
        const app::EventTotals flows = app::event_totals(comparison);
        contributed[index] = flows.contributed().cents;
        weighted_deposits += span_days > 0 ? contributed[index] * days_remaining((*dates)[index]) / span_days : 0;
        deposits.push_back(app::Deposit{(*dates)[index], Money{contributed[index]}});
        earned[index] = flows.earned().cents;
        unclassified[index] = flows.other.cents;
        income[index] = flows.dividends.cents;
        price[index] = flows.price.cents;
        const double base = totals[index - 1] + contributed[index] / 2.0;
        const double rate = base > 0 ? earned[index] / base : 0.0;
        growth *= 1.0 + rate;
        period_return[index] = std::llround(rate * 10'000);
        growth_on[index] = growth;
        cumulative_return[index] = std::llround((growth - 1.0) * 10'000);
    }

    Json json;
    json.begin_object();
    json.member_boolean("ok", true);
    json.key("dates");
    json.begin_array();
    for (Date date : *dates) {
        json.string(format_date(date));
    }
    json.end_array();
    json.key("estimated");
    json.begin_array();
    for (const auto& [date, estimated] : timeline) {
        json.boolean(estimated);
    }
    json.end_array();
    json.key("total");
    json.begin_array();
    for (std::int64_t total : totals) {
        json.number(total);
    }
    json.end_array();
    const std::pair<std::string_view, const std::vector<std::int64_t>*> flow_series[] = {
        {"contributed", &contributed},
        {"earned", &earned},
        {"unclassified", &unclassified},
        {"period_return", &period_return},
        {"cumulative_return", &cumulative_return},
        {"income", &income},
        {"price", &price},
    };
    for (const auto& [name, values] : flow_series) {
        json.key(name);
        json.begin_array();
        for (std::int64_t value : *values) {
            json.number(value);
        }
        json.end_array();
    }
    std::int64_t earned_total = 0;
    for (std::int64_t value : earned) {
        earned_total += value;
    }
    const double average_invested = totals.empty() ? 0.0 : totals.front() + weighted_deposits;
    json.member_number("average_invested", std::llround(average_invested));
    json.member_number("dollar_return",
                       average_invested > 0 ? std::llround(earned_total / average_invested * 10'000) : 0);
    json.member_boolean("exact_flows", is_exact);
    json.key("benchmarks");
    json.begin_array();
    if (app::has_benchmarks(data_dir) && !totals.empty()) {
        const auto compared = app::benchmarks(data_dir, *dates, Money{totals.front()}, deposits, average_invested);
        if (!compared) {
            return failure(compared.error());
        }
        for (const app::Benchmark& benchmark : *compared) {
            json.begin_object();
            json.member("symbol", benchmark.symbol);
            json.member("name", benchmark.name);
            json.member_number("fund_return", benchmark.return_bp);
            json.member_number("dollar_return", benchmark.dollar_return_bp);
            json.key("values");
            json.begin_array();
            for (Money value : benchmark.values) {
                json.number(value.cents);
            }
            json.end_array();
            json.end_object();
        }
    }
    json.end_array();
    const auto risk = app::risk(data_dir, *dates, growth_on);
    if (!risk) {
        return failure(risk.error());
    }
    json.key("risk");
    json.begin_object();
    json.member_number("weeks", static_cast<std::int64_t>(risk->weeks));
    json.member_number("fewest_weeks", static_cast<std::int64_t>(app::fewest_risk_weeks));
    json.member_number("risk_free", risk->risk_free_bp);
    json.key("rows");
    json.begin_array();
    for (const app::RiskRow& row : risk->rows) {
        json.begin_object();
        json.member("symbol", row.symbol);
        json.member("name", row.name);
        json.member_number("volatility", row.volatility_bp);
        json.member_number("sharpe", row.sharpe);
        json.member_boolean("has_sortino", row.sortino.has_value());
        json.member_number("sortino", row.sortino.value_or(0));
        json.member_number("worst_drop", row.worst_drop_bp);
        json.member_number("beta", row.beta);
        json.end_object();
    }
    json.end_array();
    json.end_object();
    json.key("account_flows");
    json.begin_array();
    for (std::size_t row = 0; row < flow_accounts.size(); ++row) {
        json.begin_object();
        json.member("label", flow_accounts[row]);
        json.key("contributed");
        json.begin_array();
        for (std::int64_t value : account_deposits[row]) {
            json.number(value);
        }
        json.end_array();
        json.key("income");
        json.begin_array();
        for (std::int64_t value : account_income[row]) {
            json.number(value);
        }
        json.end_array();
        json.end_object();
    }
    json.end_array();
    json.key("dimensions");
    json.begin_array();
    for (const Dimension& dimension : dimensions) {
        json.begin_object();
        json.member("name", dimension.name);
        json.key("series");
        json.begin_array();
        for (std::size_t i = 0; i < dimension.labels.size(); ++i) {
            json.begin_object();
            json.member("label", dimension.labels[i]);
            json.key("values");
            json.begin_array();
            for (std::int64_t value : dimension.values[i]) {
                json.number(value);
            }
            json.end_array();
            json.end_object();
        }
        json.end_array();
        json.end_object();
    }
    json.end_array();
    json.end_object();
    return duplicate(json.text());
}

char* pf_overview(const char* data_dir_text, const char* date_text, const char* from_text) {
    const std::filesystem::path data_dir{or_empty(data_dir_text)};
    const auto dates = oop::list_snapshots(data_dir);
    if (!dates) {
        return failure(dates.error());
    }
    if (dates->empty()) {
        return failure("There are no snapshots yet. Import a positions export to begin.");
    }
    const auto scheme = oop::read_categories(data_dir);
    if (!scheme) {
        return failure(scheme.error());
    }

    Date date = dates->back();
    if (!or_empty(date_text).empty()) {
        const auto parsed = parse_date(or_empty(date_text));
        if (!parsed) {
            return failure(parsed.error());
        }
        date = *parsed;
    }
    const auto portfolio = oop::read_snapshot(data_dir, *scheme, date);
    if (!portfolio) {
        return failure(portfolio.error());
    }

    std::int64_t version = 0;
    for (Date candidate : *dates) {
        if (candidate <= date) {
            ++version;
        }
    }

    Json json;
    json.begin_object();
    json.member_boolean("ok", true);
    json.key("dates");
    json.begin_array();
    for (Date candidate : *dates) {
        json.string(format_date(candidate));
    }
    json.end_array();
    json.member("date", format_date(date));
    json.member_number("version", version);
    json.member_number("total", portfolio->value().cents);
    write_accounts(json, *portfolio);
    write_slices(json, "by_category", oop::by_category(*portfolio, *scheme));
    write_slices(json, "by_group", oop::by_group(*portfolio, *scheme));
    write_slices(json, "by_asset_class", oop::by_asset_class(*portfolio, *scheme));
    write_slices(json, "by_account", oop::by_account(*portfolio));
    write_slices(json, "by_tax_type", oop::by_tax_type(*portfolio));

    const std::optional<Date> default_previous = app::previous_snapshot(*dates, date);
    std::optional<Date> previous = default_previous;
    if (!or_empty(from_text).empty()) {
        const auto parsed = parse_date(or_empty(from_text));
        if (!parsed) {
            return failure(parsed.error());
        }
        if (!(*parsed < date)) {
            return failure("The date to compare from must be earlier than the snapshot being viewed.");
        }
        previous = *parsed;
    }
    const bool reviewable = previous == default_previous;
    json.member("default_from", default_previous ? format_date(*default_previous) : "");
    if (previous) {
        const auto comparison = app::compare(data_dir, *scheme, *previous, date, reviewable);
        if (!comparison) {
            return failure(comparison.error());
        }
        const auto earlier = oop::read_snapshot(data_dir, *scheme, *previous);
        write_comparison(json, *comparison, *portfolio, earlier ? &*earlier : nullptr, *scheme, reviewable);
    }
    const auto report = app::audit(data_dir, *scheme, *dates, date);
    if (!report) {
        return failure(report.error());
    }
    json.key("audit");
    json.begin_object();
    json.member_boolean("passed", report->passed());
    json.member_number("failed", report->failed);
    json.member_number("warned", report->warned);
    json.key("checks");
    json.begin_array();
    for (const app::Check& check : report->checks) {
        json.begin_object();
        json.member("name", check.name);
        json.member("verdict", app::to_string(check.verdict));
        json.member("detail", check.detail);
        json.end_object();
    }
    json.end_array();
    json.end_object();
    json.end_object();
    return duplicate(json.text());
}

char* pf_verify(const char* data_dir_text, const char* export_path_text) {
    const auto result = app::verify_against(std::filesystem::path{or_empty(data_dir_text)},
                                            std::filesystem::path{or_empty(export_path_text)});
    if (!result) {
        return failure(result.error());
    }
    Json json;
    json.begin_object();
    json.member_boolean("ok", true);
    json.member("source", result->source);
    json.member("file_date", format_date(result->file_date));
    json.member("snapshot_date", format_date(result->snapshot_date));
    json.member_number("positions_checked", result->positions_checked);
    json.key("mismatches");
    json.begin_array();
    for (const app::Mismatch& mismatch : result->mismatches) {
        json.begin_object();
        json.member("account", mismatch.account);
        json.member("symbol", mismatch.symbol);
        json.member("what", mismatch.what);
        json.member("in_snapshot", mismatch.in_snapshot);
        json.member("in_file", mismatch.in_file);
        json.end_object();
    }
    json.end_array();
    json.end_object();
    return duplicate(json.text());
}

char* pf_import(const char* data_dir_text, const char* export_path_text) {
    const auto summary = app::import_file(std::filesystem::path{or_empty(data_dir_text)},
                                          std::filesystem::path{or_empty(export_path_text)});
    if (!summary) {
        return failure(summary.error());
    }
    Json json;
    json.begin_object();
    json.member_boolean("ok", true);
    json.member("source", summary->source);
    json.member("date", format_date(summary->as_of));
    json.member_number("account_count", summary->account_count);
    json.member_number("total", summary->total.cents);
    json.member_boolean("merged", summary->merged);
    json.member("base_date", summary->base_date ? format_date(*summary->base_date) : "");
    json.key("carried_forward");
    json.begin_array();
    for (const std::string& account : summary->carried_forward) {
        json.string(account);
    }
    json.end_array();
    json.key("warnings");
    json.begin_array();
    for (const std::string& warning : summary->warnings) {
        json.string(warning);
    }
    json.end_array();
    json.key("added_accounts");
    json.begin_array();
    for (const std::string& account : summary->added_accounts) {
        json.string(account);
    }
    json.end_array();
    json.key("added_securities");
    json.begin_array();
    for (const std::string& symbol : summary->added_securities) {
        json.string(symbol);
    }
    json.end_array();
    json.key("renamed");
    json.begin_array();
    for (const std::string& rename : summary->renamed) {
        json.string(rename);
    }
    json.end_array();
    json.end_object();
    return duplicate(json.text());
}

char* pf_review(const char* data_dir_text, const char* date_text, const char* account, const char* symbol,
                const char* event_text, const char* note) {
    const auto date = parse_date(or_empty(date_text));
    if (!date) {
        return failure(date.error());
    }
    const auto event = oop::parse_event(or_empty(event_text));
    if (!event) {
        return failure(event.error());
    }
    const oop::Review review{std::string{or_empty(account)}, std::string{or_empty(symbol)}, *event,
                             std::string{or_empty(note)}};
    const auto added = app::add_review(std::filesystem::path{or_empty(data_dir_text)}, *date, review);
    if (!added) {
        return failure(added.error());
    }
    Json json;
    json.begin_object();
    json.member_boolean("ok", true);
    json.end_object();
    return duplicate(json.text());
}

char* pf_resolve_account(const char* data_dir_text, const char* label_text) {
    const auto accounts = read_csv(std::filesystem::path{or_empty(data_dir_text)} / "accounts.csv");
    if (!accounts) {
        return failure(accounts.error());
    }
    const auto name_column = accounts->column("account");
    if (!name_column) {
        return failure("accounts: " + name_column.error());
    }
    const std::string resolved = oop::resolve_account(*accounts, std::string{or_empty(label_text)});
    bool is_known = false;
    for (const std::vector<std::string>& cells : accounts->rows) {
        if (cells[*name_column] == resolved) {
            is_known = true;
        }
    }
    Json json;
    json.begin_object();
    json.member_boolean("ok", true);
    json.member("account", is_known ? resolved : "");
    json.end_object();
    return duplicate(json.text());
}

namespace {

char* succeeded() {
    Json json;
    json.begin_object();
    json.member_boolean("ok", true);
    json.end_object();
    return duplicate(json.text());
}

}

char* pf_set_category(const char* data_dir, const char* symbol, const char* category) {
    const auto changed = app::set_category(std::filesystem::path{or_empty(data_dir)}, std::string{or_empty(symbol)},
                                           std::string{or_empty(category)});
    return changed ? succeeded() : failure(changed.error());
}

char* pf_set_tax_type(const char* data_dir, const char* account, const char* tax_type_text) {
    const auto tax_type = parse_tax_type(or_empty(tax_type_text));
    if (!tax_type) {
        return failure(tax_type.error());
    }
    const auto changed =
        app::set_tax_type(std::filesystem::path{or_empty(data_dir)}, std::string{or_empty(account)}, *tax_type);
    return changed ? succeeded() : failure(changed.error());
}

char* pf_years(const char* data_dir_text, const char* account_text) {
    const auto review = app::years(std::filesystem::path{or_empty(data_dir_text)}, std::string{or_empty(account_text)});
    if (!review) {
        return failure(review.error());
    }
    Json json;
    const auto optional_number = [&](std::string_view name, const std::optional<std::int64_t>& value) {
        json.key(name);
        if (value) {
            json.number(*value);
        } else {
            json.null();
        }
    };
    json.begin_object();
    json.member_boolean("ok", true);
    json.member("account", review->account);
    json.member("broker", review->broker);
    json.key("accounts");
    json.begin_array();
    for (const std::string& name : review->accounts) {
        json.string(name);
    }
    json.end_array();
    json.key("rows");
    json.begin_array();
    for (const app::YearRow& row : review->rows) {
        json.begin_object();
        json.member_number("year", row.year);
        json.member("filled_through", row.filled_through ? format_date(*row.filled_through) : "");
        const std::pair<std::string_view, const app::YearFigure*> figures[] = {
            {"income", &row.income},           {"expenses", &row.expenses}, {"contribution", &row.contribution},
            {"performance", &row.performance_bp}, {"outside", &row.outside},   {"net_worth", &row.net_worth}};
        for (const auto& [name, figure] : figures) {
            json.key(name);
            json.begin_object();
            optional_number("typed", figure->typed);
            optional_number("filled", figure->filled);
            json.end_object();
        }
        optional_number("change", row.change);
        optional_number("change_rate", row.change_bp);
        json.member("notes", row.notes);
        json.end_object();
    }
    json.end_array();
    json.end_object();
    return duplicate(json.text());
}

char* pf_set_year(const char* data_dir, const char* year_text, const char* field, const char* value) {
    const auto day = parse_date(std::string{or_empty(year_text)} + "-01-01");
    if (!day) {
        return failure("That is not a year.");
    }
    const auto saved = app::set_year(std::filesystem::path{or_empty(data_dir)}, static_cast<int>(day->year()),
                                     std::string{or_empty(field)}, std::string{or_empty(value)});
    return saved ? succeeded() : failure(saved.error());
}

char* pf_life(const char* data_dir_text) {
    const std::filesystem::path data_dir{or_empty(data_dir_text)};
    const auto review = app::years(data_dir, "");
    if (!review) {
        return failure(review.error());
    }
    Money today;
    if (!review->rows.empty()) {
        today = Money{review->rows.back().net_worth.shown().value_or(0)};
    }
    const auto birth = app::birth_date(data_dir);
    if (!birth) {
        return failure(birth.error());
    }
    std::optional<int> age;
    const auto dates = oop::list_snapshots(data_dir);
    if (*birth && dates && !dates->empty()) {
        age = app::age_on(**birth, dates->back());
    }
    app::Holdings held;
    held.net_worth = today;
    if (dates && !dates->empty()) {
        const auto scheme = oop::read_categories(data_dir);
        if (!scheme) {
            return failure(scheme.error());
        }
        const auto latest = oop::read_snapshot(data_dir, *scheme, dates->back());
        if (!latest) {
            return failure(latest.error());
        }
        for (const oop::Account& account : latest->accounts()) {
            if (account.tax_type() == TaxType::Roth || account.tax_type() == TaxType::Traditional) {
                held.retirement += account.value();
            }
        }
        for (const oop::Slice& slice : oop::by_asset_class(*latest, *scheme)) {
            if (slice.label == "Equities" && latest->value().cents > 0) {
                held.stocks = static_cast<double>(slice.value.cents) / latest->value().cents;
            }
        }
        if (app::has_history(data_dir)) {
            const auto money = app::money_history(data_dir);
            if (!money) {
                return failure(money.error());
            }
            const auto last = std::chrono::sys_days{dates->back()};
            const auto covered = money->first ? last - std::chrono::sys_days{*money->first} : std::chrono::days{0};
            for (const app::MoneyMove& move : money->moves) {
                const oop::Account* account = latest->find_account(move.account);
                const auto age_in_days = last - std::chrono::sys_days{move.date};
                if (covered >= std::chrono::days{330} && account != nullptr && move.kind == app::MoveKind::Deposit &&
                    (account->tax_type() == TaxType::Roth || account->tax_type() == TaxType::Traditional) &&
                    age_in_days >= std::chrono::days{0} && age_in_days < std::chrono::days{365}) {
                    held.contributed += move.amount;
                }
            }
            held.contributed = std::max(held.contributed, Money{});
        }
    }
    const auto life = app::life(data_dir, held, age);
    if (!life) {
        return failure(life.error());
    }
    Json json;
    const auto optional_age = [&](std::string_view name, const std::optional<int>& value) {
        json.key(name);
        if (value) {
            json.number(*value);
        } else {
            json.null();
        }
    };
    const auto write_values = [&](std::string_view name, const std::vector<app::LifeValue>& values) {
        json.key(name);
        json.begin_array();
        for (const app::LifeValue& value : values) {
            json.begin_object();
            json.member("item", value.item);
            json.member_number("value", value.value);
            json.member_number("fallback", value.fallback);
            json.member_boolean("is_typed", value.is_typed);
            if (value.before) {
                json.member_number("before", *value.before);
            }
            json.end_object();
        }
        json.end_array();
    };
    const auto write_pay = [&](const app::Pay& pay) {
        json.begin_object();
        json.member_boolean("is_given", pay.is_given);
        json.member_number("total", pay.check.total.cents);
        json.member_number("federal", pay.check.federal.cents);
        json.member_number("state", pay.check.state.cents);
        json.member_number("city", pay.check.city.cents);
        json.member_number("payroll", pay.check.payroll.cents);
        json.member_number("own", pay.check.own_401k.cents);
        json.member_number("match", pay.check.match.cents);
        json.member_number("take_home", pay.check.take_home.cents);
        json.end_object();
    };
    json.begin_object();
    json.member_boolean("ok", true);
    json.member_number("today", today.cents);
    json.member_number("retirement_today", held.retirement.cents);
    json.member_number("stocks_percent", static_cast<std::int64_t>(held.stocks * 100.0 + 0.5));
    json.member_number("mix_growth", life->mix_growth);
    json.key("pay");
    write_pay(life->pay);
    json.member_number("mix_crash", life->mix_crash);
    json.member_number("lasts_to", life->lasts_to);
    if (life->shortfall) {
        json.key("shortfall");
        json.begin_object();
        json.member_number("first_age", life->shortfall->first_age);
        json.member_number("last_age", life->shortfall->last_age);
        json.member_number("worst", life->shortfall->worst.cents);
        json.end_object();
    }
    optional_age("mistake", life->mistake);
    json.key("stages");
    json.begin_array();
    for (const app::Stage& stage : life->stages) {
        json.begin_object();
        json.member_number("first_age", stage.first_age);
        json.member_number("last_age", stage.last_age);
        json.member_number("own_pay", stage.own_pay.cents);
        json.member_number("partner_pay", stage.partner_pay.cents);
        json.member_number("contributed", stage.contributed.cents);
        for (const auto& [name, lines] : {std::pair{"budget", &stage.budget}, std::pair{"income", &stage.income}}) {
            json.key(name);
            json.begin_array();
            for (const app::BudgetLine& line : *lines) {
                json.begin_object();
                json.member("item", line.item);
                json.member_number("amount", line.amount.cents);
                json.member("source", line.source);
                json.end_object();
            }
            json.end_array();
        }
        json.end_object();
    }
    json.end_array();
    if (life->left_behind) {
        json.member_number("left_behind", life->left_behind->cents);
        json.member_number("left_in_home", life->left_in_home.cents);
    }
    json.member("birth_date", *birth ? format_date(**birth) : "");
    optional_age("current_age", life->current_age);
    optional_age("age_from_birth", age);
    json.key("templates");
    json.begin_array();
    for (const std::string& name : app::decision_templates()) {
        json.string(name);
    }
    json.end_array();
    write_values("base", life->base);
    json.key("decisions");
    json.begin_array();
    for (const app::Decision& decision : life->decisions) {
        json.begin_object();
        json.member("name", decision.name);
        json.member("about", decision.about);
        json.member("kind", decision.kind);
        json.member("until_decision", decision.until_decision);
        json.member("warning", decision.warning);
        json.member_boolean("is_job", decision.is_job);
        json.member_boolean("is_on", decision.is_on);
        optional_age("from_age", decision.from_age);
        optional_age("from_age_fallback", decision.from_age_fallback);
        json.member_boolean("is_from_age_typed", decision.is_from_age_typed);
        optional_age("until_age", decision.until_age);
        optional_age("for_years", decision.for_years);
        if (decision.partner) {
            json.key("partner");
            json.begin_object();
            json.member_number("take_home", decision.partner->take_home.cents);
            json.member_number("saved", decision.partner->saved.cents);
            json.member_number("tax_saved", decision.partner->tax_saved.cents);
            json.end_object();
        }
        optional_age("earliest", decision.earliest);
        optional_age("earliest_safe", decision.earliest_safe);
        write_values("effects", decision.effects);
        json.key("pay");
        if (decision.pay) {
            write_pay(*decision.pay);
        } else {
            json.null();
        }
        json.end_object();
    }
    json.end_array();
    const auto write_steps = [&](std::string_view name, const std::vector<app::LifeStep>& steps, bool is_brief) {
        json.key(name);
        json.begin_array();
        for (const app::LifeStep& step : steps) {
            const std::size_t skipped = is_brief && !step.years.empty() ? step.years.size() - 1 : 0;
            json.begin_object();
            json.member("decision", step.decision);
            optional_age("runs_out", step.runs_out);
            json.key("years");
            json.begin_array();
            for (const app::LifeYear& year : std::span{step.years}.subspan(skipped)) {
                json.begin_array();
                for (const std::int64_t value :
                     {std::int64_t{year.age}, year.invested.cents, year.net_worth.cents, year.assets.cents,
                      year.invested_today.cents, year.net_worth_today.cents, year.assets_today.cents, year.contributed.cents,
                      year.contributed_today.cents, year.pay_today.cents, year.housing_today.cents, year.costs_today.cents,
                      static_cast<std::int64_t>(std::llround(year.prices * 1'000'000.0)), year.partner_today.cents}) {
                    json.number(value);
                }
                json.end_array();
            }
            json.end_array();
            json.end_object();
        }
        json.end_array();
    };
    write_steps("steps", life->steps, false);
    write_steps("without", life->without, true);
    write_steps("crashed", life->crashed ? std::vector{*life->crashed} : std::vector<app::LifeStep>{}, false);
    json.end_object();
    return duplicate(json.text());
}

char* pf_set_life(const char* data_dir, const char* kind, const char* name, const char* item, const char* value) {
    const auto saved =
        app::set_life(std::filesystem::path{or_empty(data_dir)}, std::string{or_empty(kind)}, std::string{or_empty(name)},
                      std::string{or_empty(item)}, std::string{or_empty(value)});
    return saved ? succeeded() : failure(saved.error());
}

char* pf_add_decision(const char* data_dir, const char* template_name, const char* name) {
    const auto saved = app::add_decision(std::filesystem::path{or_empty(data_dir)},
                                         std::string{or_empty(template_name)}, std::string{or_empty(name)});
    return saved ? succeeded() : failure(saved.error());
}

char* pf_rename_decision(const char* data_dir, const char* from, const char* to) {
    const auto saved = app::rename_decision(std::filesystem::path{or_empty(data_dir)}, std::string{or_empty(from)},
                                            std::string{or_empty(to)});
    return saved ? succeeded() : failure(saved.error());
}

char* pf_delete_decision(const char* data_dir, const char* name) {
    const auto saved = app::delete_decision(std::filesystem::path{or_empty(data_dir)}, std::string{or_empty(name)});
    return saved ? succeeded() : failure(saved.error());
}

char* pf_set_birth_date(const char* data_dir_text, const char* date_text) {
    const std::filesystem::path data_dir{or_empty(data_dir_text)};
    std::optional<Date> birth;
    if (!or_empty(date_text).empty()) {
        const auto parsed = parse_date(or_empty(date_text));
        if (!parsed) {
            return failure(parsed.error());
        }
        birth = *parsed;
    }
    const auto saved = app::set_birth_date(data_dir, birth);
    return saved ? succeeded() : failure(saved.error());
}

char* pf_backup(const char* data_dir_text, const char* destination_text) {
    const std::filesystem::path data_dir{or_empty(data_dir_text)};
    const std::filesystem::path destination =
        or_empty(destination_text).empty() ? data_dir / "backups" : std::filesystem::path{or_empty(destination_text)};
    const auto saved = app::backup(data_dir, destination, "manual");
    if (!saved) {
        return failure(saved.error());
    }
    Json json;
    json.begin_object();
    json.member_boolean("ok", true);
    json.member("path", saved->string());
    json.end_object();
    return duplicate(json.text());
}

void pf_free(char* text) {
    std::free(text);
}
