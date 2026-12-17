#include "portfolio_c.h"

#include "app/service.hpp"
#include "capi/json.hpp"
#include "core/date.hpp"
#include "core/money.hpp"
#include "oop/allocation.hpp"
#include "oop/loader.hpp"
#include "oop/reconcile.hpp"

#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <filesystem>
#include <format>
#include <memory>
#include <string>
#include <string_view>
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

void write_comparison(Json& json, const app::Comparison& comparison) {
    const oop::PortfolioDiff& changes = comparison.changes;
    const oop::ReconcileReport& report = comparison.report;

    Money bought;
    Money sold;
    Money dividends;
    Money price = changes.market_total;
    Money cash;
    Money other;
    for (const oop::ReviewItem& item : report.items) {
        const oop::Change& change = changes.changes[item.change_index];
        const Money moved = change.activity_effect + change.unattributed_effect;
        switch (item.event) {
        case oop::Event::Bought:
            bought += moved;
            break;
        case oop::Event::Sold:
            sold += moved;
            break;
        case oop::Event::ReinvestedDividend:
            dividends += moved;
            break;
        case oop::Event::PriceChange:
            price += moved;
            break;
        case oop::Event::CashMoved:
            cash += moved;
            break;
        case oop::Event::Other:
            other += moved;
            break;
        }
    }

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
    json.end_object();

    json.key("reconcile");
    json.begin_object();
    json.member_boolean("reconciled", report.reconciled());
    json.member_number("open_items", report.open_items + report.unmatched.size());
    json.member_number("outstanding", report.outstanding.cents);
    json.member_number("total_items", report.items.size());
    json.key("items");
    json.begin_array();
    for (const oop::ReviewItem& item : report.items) {
        const oop::Change& change = changes.changes[item.change_index];
        json.begin_object();
        json.member("account", item.account);
        json.member("symbol", item.symbol);
        json.member("event", oop::to_string(item.event));
        json.member("suggested", oop::to_string(item.suggested));
        json.member_boolean("reviewed", item.reviewed);
        json.member("note", item.note);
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

char* pf_overview(const char* data_dir_text, const char* date_text) {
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

    const std::optional<Date> previous = app::previous_snapshot(*dates, date);
    if (previous) {
        const auto comparison = app::compare(data_dir, *scheme, *previous, date);
        if (!comparison) {
            return failure(comparison.error());
        }
        write_comparison(json, *comparison);
    }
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

void pf_free(char* text) {
    std::free(text);
}
