#include "portfolio_c.h"

#include "app/audit.hpp"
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
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <format>
#include <memory>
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

char* pf_history(const char* data_dir_text, int include_estimates) {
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
        auto portfolio =
            oop::read_snapshot(data_dir, *scheme, (*dates)[index], timeline[index].second ? "estimates" : "snapshots");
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

    std::vector<std::int64_t> contributed(dates->size(), 0);
    std::vector<std::int64_t> earned(dates->size(), 0);
    std::vector<std::int64_t> unclassified(dates->size(), 0);
    std::vector<std::int64_t> period_return(dates->size(), 0);
    std::vector<std::int64_t> cumulative_return(dates->size(), 0);
    double growth = 1.0;
    for (std::size_t index = 1; index < dates->size(); ++index) {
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
        earned[index] = flows.earned().cents;
        unclassified[index] = flows.other.cents;
        const double base = totals[index - 1] + contributed[index] / 2.0;
        const double rate = base > 0 ? earned[index] / base : 0.0;
        growth *= 1.0 + rate;
        period_return[index] = std::llround(rate * 10'000);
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
    };
    for (const auto& [name, values] : flow_series) {
        json.key(name);
        json.begin_array();
        for (std::int64_t value : *values) {
            json.number(value);
        }
        json.end_array();
    }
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
