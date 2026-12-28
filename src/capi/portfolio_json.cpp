#include "capi/portfolio_json.hpp"

#include "capi/json.hpp"
#include "core/money.hpp"
#include "oop/allocation.hpp"
#include "oop/loader.hpp"
#include "oop/reconcile.hpp"

#include <algorithm>
#include <cstdint>
#include <format>
#include <memory>
#include <string_view>
#include <utility>

namespace portfolio::capi {

namespace {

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

void write_item(Json& json, const oop::ReviewItem& item, const std::vector<oop::Change>& changes, const oop::Portfolio& now,
                const oop::Portfolio& then) {
    const oop::Change& change = item.total;
    json.begin_object();
    json.member("account", item.parts.size() == 1 ? change.account
                                                  : std::format("{} accounts", item.parts.size()));
    json.member("symbol", item.symbol);
    json.member("event", oop::to_string(item.event));
    json.member("suggested", oop::to_string(item.suggested));
    json.member_boolean("reviewed", item.reviewed);
    json.member("note", item.note);
    const oop::Holding* holding = oop::find_holding(now, item.symbol);
    if (holding == nullptr) {
        holding = oop::find_holding(then, item.symbol);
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
        const oop::Change& part = changes[index];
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

void write_comparison(Json& json, const app::Comparison& comparison, const oop::Portfolio& now,
                      const oop::Portfolio& then, const oop::CategoryScheme& scheme, bool reviewable) {
    const oop::PortfolioDiff& changes = comparison.changes;
    const oop::ReconcileReport& report = comparison.report;

    const app::EventTotals totals = app::event_totals(comparison);

    json.key("diff");
    json.begin_object();
    json.member("from", format_date(changes.from));
    json.member("to", format_date(changes.to));
    json.member_number("old_total", changes.old_total.cents);
    json.member_number("new_total", changes.new_total.cents);
    json.member_number("bought", totals.bought.cents);
    json.member_number("sold", totals.sold.cents);
    json.member_number("dividends", totals.dividends.cents);
    json.member_number("price", totals.price.cents);
    json.member_number("cash", totals.cash.cents);
    json.member_number("other", totals.other.cents);
    json.key("allocation");
    json.begin_array();
    const std::vector<oop::Slice> before = oop::by_category(then, scheme);
    const std::vector<oop::Slice> after = oop::by_category(now, scheme);
    for (std::size_t i = 0; i < after.size() && i < before.size(); ++i) {
        json.begin_object();
        json.member("label", after[i].label);
        json.member_number("old_value", before[i].value.cents);
        json.member_number("new_value", after[i].value.cents);
        json.end_object();
    }
    json.end_array();
    json.end_object();

    json.key("reconcile");
    json.begin_object();
    json.member_boolean("reconciled", report.reconciled());
    json.member_count("open_items", report.open_items + report.unmatched.size());
    json.member_number("outstanding", report.outstanding.cents);
    json.member_count("total_items", report.items.size());
    json.member_boolean("reviewable", reviewable);
    write_list(json, "items", report.items, [&](Json& to, const oop::ReviewItem& item) { write_item(to, item, changes.changes, now, then); });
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

void write_audit(Json& json, const app::AuditReport& report) {
    json.key("audit");
    json.begin_object();
    json.member_boolean("passed", report.passed());
    json.member_count("failed", report.failed);
    json.member_count("warned", report.warned);
    write_list(json, "checks", report.checks, [](Json& to, const app::Check& check) {
        to.begin_object();
        to.member("name", check.name);
        to.member("verdict", app::to_string(check.verdict));
        to.member("detail", check.detail);
        to.end_object();
    });
    json.end_object();
}

}

std::expected<Overview, std::string> read_overview(const std::filesystem::path& data_dir, std::optional<Date> date, std::optional<Date> earlier) {
    auto dates = oop::list_snapshots(data_dir);
    if (!dates) {
        return std::unexpected(dates.error());
    }
    if (dates->empty()) {
        return std::unexpected("There are no snapshots yet. Import a positions export to begin.");
    }
    auto scheme = oop::read_categories(data_dir);
    if (!scheme) {
        return std::unexpected(scheme.error());
    }
    const Date shown = date.value_or(dates->back());
    auto portfolio = oop::read_snapshot(data_dir, *scheme, shown);
    if (!portfolio) {
        return std::unexpected(portfolio.error());
    }
    if (earlier && !(*earlier < shown)) {
        return std::unexpected("The date to compare from must be earlier than the snapshot being viewed.");
    }
    auto report = app::audit(data_dir, *scheme, *dates, shown);
    if (!report) {
        return std::unexpected(report.error());
    }
    Overview overview{.dates = std::move(*dates), .date = shown, .scheme = std::move(*scheme), .portfolio = std::move(*portfolio), .audit = std::move(*report)};
    overview.usual_earlier = app::previous_snapshot(overview.dates, shown);
    const std::optional<Date> compared = earlier ? earlier : overview.usual_earlier;
    overview.is_reviewable = compared == overview.usual_earlier;
    if (compared) {
        auto then = oop::read_snapshot(data_dir, overview.scheme, *compared);
        if (!then) {
            return std::unexpected(then.error());
        }
        auto comparison = app::compare(data_dir, overview.scheme, *compared, shown, overview.is_reviewable);
        if (!comparison) {
            return std::unexpected(comparison.error());
        }
        overview.earlier = std::move(*then);
        overview.comparison = std::move(*comparison);
    }
    return overview;
}

std::string overview_json(const Overview& overview) {
    const oop::Portfolio& portfolio = overview.portfolio;
    const oop::CategoryScheme& scheme = overview.scheme;
    Json json;
    json.begin_object();
    json.member_boolean("ok", true);
    write_list(json, "dates", overview.dates, [](Json& to, Date date) { to.string(format_date(date)); });
    json.member("date", format_date(overview.date));
    json.member_number("version", std::ranges::count_if(overview.dates, [&](Date date) { return date <= overview.date; }));
    json.member_number("total", portfolio.value().cents);
    write_accounts(json, portfolio);
    write_slices(json, "by_category", oop::by_category(portfolio, scheme));
    write_slices(json, "by_group", oop::by_group(portfolio, scheme));
    write_slices(json, "by_asset_class", oop::by_asset_class(portfolio, scheme));
    write_slices(json, "by_account", oop::by_account(portfolio));
    write_slices(json, "by_tax_type", oop::by_tax_type(portfolio));
    json.member("default_from", overview.usual_earlier ? format_date(*overview.usual_earlier) : "");
    if (overview.comparison) {
        write_comparison(json, *overview.comparison, portfolio, *overview.earlier, scheme, overview.is_reviewable);
    }
    write_audit(json, overview.audit);
    json.end_object();
    return json.text();
}

std::string verification_json(const app::Verification& result) {
    Json json;
    json.begin_object();
    json.member_boolean("ok", true);
    json.member("source", result.source);
    json.member("file_date", format_date(result.file_date));
    json.member("snapshot_date", format_date(result.snapshot_date));
    json.member_count("positions_checked", result.positions_checked);
    json.key("mismatches");
    json.begin_array();
    for (const app::Mismatch& mismatch : result.mismatches) {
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
    return json.text();
}

std::string import_json(const app::ImportSummary& summary) {
    Json json;
    json.begin_object();
    json.member_boolean("ok", true);
    json.member("source", summary.source);
    json.member("date", format_date(summary.as_of));
    json.member_count("account_count", summary.account_count);
    json.member_number("total", summary.total.cents);
    json.member_boolean("merged", summary.merged);
    json.member("base_date", summary.base_date ? format_date(*summary.base_date) : "");
    write_strings(json, "carried_forward", summary.carried_forward);
    write_strings(json, "warnings", summary.warnings);
    write_strings(json, "added_accounts", summary.added_accounts);
    write_strings(json, "added_securities", summary.added_securities);
    write_strings(json, "renamed", summary.renamed);
    json.end_object();
    return json.text();
}

}
