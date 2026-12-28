/*
 * Command-line front end for the engine.
 *
 *   portfolio snapshots <data_dir>
 *   portfolio show <data_dir> [YYYY-MM-DD]
 *   portfolio diff <data_dir> [FROM TO]
 *   portfolio reconcile <data_dir> [FROM TO]
 *   portfolio import <data_dir> <schwab_or_fidelity_positions.csv>
 *   portfolio audit <data_dir> [YYYY-MM-DD]
 *   portfolio verify <data_dir> <positions_export.csv>
 *   portfolio estimates <data_dir> <START-YYYY-MM-DD>
 *
 * show defaults to the latest snapshot; diff and reconcile default to the
 * latest two.
 */
#include "app/audit.hpp"
#include "app/comparison.hpp"
#include "app/estimate.hpp"
#include "app/import_file.hpp"
#include "app/verify.hpp"
#include "core/date.hpp"
#include "core/money.hpp"
#include "oop/allocation.hpp"
#include "oop/diff.hpp"
#include "oop/loader.hpp"
#include "oop/reconcile.hpp"

#include <cstdio>
#include <filesystem>
#include <format>
#include <memory>
#include <optional>
#include <print>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace portfolio;

int fail(std::string_view message) {
    std::println(stderr, "error: {}", message);
    return 1;
}

int usage() {
    std::println(stderr, "usage: portfolio snapshots <data_dir>");
    std::println(stderr, "       portfolio show <data_dir> [YYYY-MM-DD]");
    std::println(stderr, "       portfolio diff <data_dir> [FROM TO]");
    std::println(stderr, "       portfolio reconcile <data_dir> [FROM TO]");
    std::println(stderr, "       portfolio import <data_dir> <schwab_or_fidelity_positions.csv>");
    std::println(stderr, "       portfolio audit <data_dir> [YYYY-MM-DD]");
    std::println(stderr, "       portfolio verify <data_dir> <positions_export.csv>");
    std::println(stderr, "       portfolio estimates <data_dir> <START-YYYY-MM-DD>");
    return 2;
}

void print_slices(std::string_view title, const std::vector<oop::Slice>& slices, Money total) {
    std::println("\n{}", title);
    for (const oop::Slice& slice : slices) {
        std::println("  {:<38}{:>16}{:>8}", slice.label, format_money(slice.value),
                     format_percent(slice.value, total));
    }
}

void print_holdings(const oop::Portfolio& portfolio) {
    const Money total = portfolio.value();
    for (const oop::Account& account : portfolio.accounts()) {
        const std::string heading =
            std::format("{} / {} ({})", account.broker(), account.name(), to_string(account.tax_type()));
        std::println("\n{:<70}{:>16}{:>8}", heading, format_money(account.value()),
                     format_percent(account.value(), total));
        for (const std::unique_ptr<oop::Holding>& holding : account.holdings()) {
            const std::string shares = holding->shares() ? format_quantity(*holding->shares()) : "";
            const std::string price = holding->price() ? format_price(*holding->price()) : "";
            const std::string gain =
                holding->cost_basis() ? format_signed_money(holding->value() - *holding->cost_basis()) : "";
            std::println("  {:<8}{:<38}{:>12}{:>10}{:>16}{:>8}{:>14}  {}", holding->symbol(), holding->category(),
                         shares, price, format_money(holding->value()), format_percent(holding->value(), total),
                         gain, holding->note());
        }
    }
}

int show(const std::filesystem::path& data_dir, const oop::CategoryScheme& scheme, const std::vector<Date>& dates,
         Date date) {
    const auto portfolio = oop::read_snapshot(data_dir, scheme, date);
    if (!portfolio) {
        return fail(portfolio.error());
    }
    const Money total = portfolio->value();

    std::println("Portfolio as of {}: {}", format_date(date), format_money(total));
    const std::optional<Date> previous = app::previous_snapshot(dates, date);
    if (previous) {
        const auto comparison = app::compare(data_dir, scheme, *previous, date);
        if (!comparison) {
            return fail(comparison.error());
        }
        if (comparison->report.reconciled()) {
            std::println("Reconciled against {}", format_date(*previous));
        } else {
            std::println("NOT RECONCILED: {} of {} changes since {} still to review",
                         comparison->report.open_items + comparison->report.unmatched.size(),
                         comparison->report.items.size(), format_date(*previous));
        }
    }
    print_holdings(*portfolio);
    print_slices("By category", oop::by_category(*portfolio, scheme), total);
    print_slices("By group", oop::by_group(*portfolio, scheme), total);
    print_slices("By asset class", oop::by_asset_class(*portfolio, scheme), total);
    print_slices("By account", oop::by_account(*portfolio), total);
    print_slices("By tax type", oop::by_tax_type(*portfolio), total);
    return 0;
}

int import_export(const std::filesystem::path& data_dir, const std::filesystem::path& export_path) {
    const auto summary = app::import_file(data_dir, export_path);
    if (!summary) {
        return fail(summary.error());
    }
    std::println("Imported {} {} accounts as of {}: {}", summary->account_count, summary->source,
                 format_date(summary->as_of), format_money(summary->total));
    for (const std::string& account : summary->carried_forward) {
        if (summary->merged) {
            std::println("  kept from the existing {} snapshot: {}", format_date(summary->as_of), account);
        } else {
            std::println("  carried forward unchanged from {}: {}", format_date(*summary->base_date), account);
        }
    }
    for (const std::string& warning : summary->warnings) {
        std::println("  warning: {}", warning);
    }
    for (const std::string& account : summary->added_accounts) {
        std::println("  new account added to accounts.csv with an unknown tax type: {}", account);
    }
    for (const std::string& rename : summary->renamed) {
        std::println("  ticker change recognised: {}", rename);
    }
    for (const std::string& symbol : summary->added_securities) {
        std::println("  new symbol added to securities.csv as Uncategorized: {}", symbol);
    }
    std::println("{} {}", summary->merged ? "Updated" : "Wrote", summary->written.string());
    return 0;
}

int show_audit(const std::filesystem::path& data_dir, const oop::CategoryScheme& scheme,
               const std::vector<Date>& dates, Date date) {
    const auto report = app::audit(data_dir, scheme, dates, date);
    if (!report) {
        return fail(report.error());
    }
    std::println("Accuracy checks for {}", format_date(date));
    for (const app::Check& check : report->checks) {
        std::println("  {:<5}{}", app::to_string(check.verdict), check.name);
        std::println("       {}", check.detail);
    }
    std::println("\n{} checks, {} failed, {} to look at", report->checks.size(), report->failed, report->warned);
    return report->passed() ? 0 : 1;
}

int show_verify(const std::filesystem::path& data_dir, const std::filesystem::path& export_path) {
    const auto result = app::verify_against(data_dir, export_path);
    if (!result) {
        return fail(result.error());
    }
    std::println("Checked the {} snapshot against the {} file dated {}", format_date(result->snapshot_date),
                 result->source, format_date(result->file_date));
    if (result->snapshot_date != result->file_date) {
        std::println("  The dates differ, so only share counts and missing positions were compared.");
    }
    for (const app::Mismatch& mismatch : result->mismatches) {
        std::println("  {:<24}{:<8}{:<38} snapshot {} / file {}", mismatch.account, mismatch.symbol, mismatch.what,
                     mismatch.in_snapshot, mismatch.in_file);
    }
    std::println("{} positions checked, {} differences", result->positions_checked, result->mismatches.size());
    return result->mismatches.empty() ? 0 : 1;
}

int show_reconcile(const std::filesystem::path& data_dir, const oop::CategoryScheme& scheme, Date from, Date to) {
    const auto comparison = app::compare(data_dir, scheme, from, to);
    if (!comparison) {
        return fail(comparison.error());
    }
    const oop::ReconcileReport& report = comparison->report;

    std::println("Reviewing {} against {}, smallest change first", format_date(to), format_date(from));
    std::println("\n  {:<10}{:<22}{:<24}{:<8}{:<44}{:>14}", "", "event", "account", "symbol", "what happened",
                 "change");
    for (const oop::ReviewItem& item : report.items) {
        const std::string where =
            item.parts.size() == 1 ? item.total.account : std::format("{} accounts", item.parts.size());
        std::println("  {:<10}{:<22}{:<24}{:<8}{:<44}{:>14}", item.reviewed ? "reviewed" : "to review",
                     oop::to_string(item.event), where, item.symbol, app::summarize(item.total),
                     format_signed_money(item.impact));
    }
    for (const oop::Review& review : report.unmatched) {
        std::println("  review matches no change: {} {} {}", review.account, review.symbol,
                     oop::to_string(review.event));
    }
    if (report.reconciled()) {
        std::println("\nReconciled.");
        return 0;
    }
    std::println("\nNot reconciled: {} of {} still to review, {} of change among them.",
                 report.open_items + report.unmatched.size(), report.items.size(),
                 format_money(report.outstanding));
    return 1;
}

int show_diff(const std::filesystem::path& data_dir, const oop::CategoryScheme& scheme, Date from, Date to) {
    const auto comparison = app::compare(data_dir, scheme, from, to);
    if (!comparison) {
        return fail(comparison.error());
    }
    const oop::PortfolioDiff& result = comparison->changes;

    std::println("Changes from {} to {}", format_date(result.from), format_date(result.to));
    std::println("  {:<20}{:>16}", "Before", format_money(result.old_total));
    std::println("  {:<20}{:>16}", "After", format_money(result.new_total));
    std::println("  {:<20}{:>16}", "Market movement", format_signed_money(result.market_total));
    std::println("  {:<20}{:>16}", "Activity", format_signed_money(result.activity_total));
    std::println("  {:<20}{:>16}", "Unattributed", format_signed_money(result.unattributed_total));

    std::println("\n  {:<24}{:<8}{:<16}{:<34}{:>14}{:>14}{:>14}", "account", "symbol", "change", "detail", "market",
                 "activity", "unattributed");
    for (const oop::Change& change : result.changes) {
        std::println("  {:<24}{:<8}{:<16}{:<34}{:>14}{:>14}{:>14}", change.account, change.symbol,
                     oop::to_string(change.kind), app::describe(change), format_signed_money(change.market_effect),
                     format_signed_money(change.activity_effect), format_signed_money(change.unattributed_effect));
    }
    return 0;
}

}

int main(int argc, char** argv) {
    const std::vector<std::string> args(argv + 1, argv + argc);
    if (args.size() < 2) {
        return usage();
    }
    const std::string& command = args[0];
    const std::filesystem::path data_dir = args[1];

    if (command == "import" && args.size() == 3) {
        return import_export(data_dir, args[2]);
    }
    if (command == "verify" && args.size() == 3) {
        return show_verify(data_dir, args[2]);
    }
    if (command == "estimates" && args.size() == 3) {
        const auto start = parse_date(args[2]);
        if (!start) {
            return fail(start.error());
        }
        const auto result = app::build_estimates(data_dir, *start);
        if (!result) {
            return fail(result.error());
        }
        std::println("Rebuilt {} weeks, {} to {}, from {} transactions", result->weeks, result->first, result->last,
                     result->transactions);
        for (const app::ShareMismatch& mismatch : result->mismatches) {
            std::println("  mismatch {} {} {}: held {}, rebuilt {}", mismatch.date, mismatch.account,
                         mismatch.symbol, mismatch.held, mismatch.rebuilt);
        }
        for (const std::string& note : result->notes) {
            std::println("  note: {}", note);
        }
        return result->mismatches.empty() ? 0 : 1;
    }

    const auto dates = oop::list_snapshots(data_dir);
    if (!dates) {
        return fail(dates.error());
    }

    if (command == "snapshots" && args.size() == 2) {
        for (Date date : *dates) {
            std::println("{}", format_date(date));
        }
        return 0;
    }

    const auto scheme = oop::read_categories(data_dir);
    if (!scheme) {
        return fail(scheme.error());
    }

    if (command == "audit" && args.size() <= 3) {
        if (args.size() == 3) {
            const auto date = parse_date(args[2]);
            return date ? show_audit(data_dir, *scheme, *dates, *date) : fail(date.error());
        }
        if (dates->empty()) {
            return fail("no snapshots found");
        }
        return show_audit(data_dir, *scheme, *dates, dates->back());
    }

    if (command == "show" && args.size() <= 3) {
        if (args.size() == 3) {
            const auto date = parse_date(args[2]);
            return date ? show(data_dir, *scheme, *dates, *date) : fail(date.error());
        }
        if (dates->empty()) {
            return fail("no snapshots found");
        }
        return show(data_dir, *scheme, *dates, dates->back());
    }

    const bool is_diff = command == "diff";
    if (!is_diff && command != "reconcile") {
        return usage();
    }

    Date from;
    Date to;
    if (args.size() == 4) {
        const auto parsed_from = parse_date(args[2]);
        if (!parsed_from) {
            return fail(parsed_from.error());
        }
        const auto parsed_to = parse_date(args[3]);
        if (!parsed_to) {
            return fail(parsed_to.error());
        }
        from = *parsed_from;
        to = *parsed_to;
    } else if (args.size() == 2) {
        if (dates->size() < 2) {
            return fail("need at least two snapshots to compare");
        }
        from = (*dates)[dates->size() - 2];
        to = dates->back();
    } else {
        return usage();
    }

    if (is_diff) {
        return show_diff(data_dir, *scheme, from, to);
    }
    return show_reconcile(data_dir, *scheme, from, to);
}
