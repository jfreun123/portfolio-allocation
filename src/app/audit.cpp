#include "app/audit.hpp"

#include "app/estimate.hpp"
#include "app/service.hpp"
#include "core/csv.hpp"
#include "dod/convert.hpp"
#include "dod/ops.hpp"
#include "import/positions.hpp"
#include "oop/allocation.hpp"
#include "oop/diff.hpp"
#include "oop/import.hpp"
#include "oop/loader.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <fstream>
#include <memory>
#include <system_error>

namespace portfolio::app {

namespace {

constexpr int large_price_move_percent = 20;
constexpr int large_share_move_percent = 25;
constexpr int loose_price_percent = 2;
constexpr std::int64_t loose_cash_cents = 100;

void add(AuditReport& report, std::string name, Verdict verdict, std::string detail) {
    if (verdict == Verdict::Fail) {
        ++report.failed;
    } else if (verdict == Verdict::Warn) {
        ++report.warned;
    }
    report.checks.push_back(Check{std::move(name), verdict, std::move(detail)});
}

std::string joined(const std::vector<std::string>& parts) {
    std::string text;
    for (const std::string& part : parts) {
        text += text.empty() ? part : "; " + part;
    }
    return text;
}

Money sum(const std::vector<oop::Slice>& slices) {
    Money total;
    for (const oop::Slice& slice : slices) {
        total += slice.value;
    }
    return total;
}

std::int64_t magnitude(std::int64_t value) {
    return value < 0 ? -value : value;
}

std::filesystem::path sources_path(const std::filesystem::path& data_dir, Date snapshot) {
    return data_dir / "sources" / (format_date(snapshot) + ".csv");
}

void check_totals(AuditReport& report, const oop::Portfolio& portfolio, const oop::CategoryScheme& scheme) {
    Money by_holding;
    std::size_t holdings = 0;
    std::vector<std::string> odd;
    for (const oop::Account& account : portfolio.accounts()) {
        for (const std::unique_ptr<oop::Holding>& holding : account.holdings()) {
            by_holding += holding->value();
            ++holdings;
            const bool bad_shares = holding->shares() && holding->shares()->ten_thousandths <= 0;
            const bool bad_price = holding->price() && holding->price()->ten_thousandths <= 0;
            if (bad_shares || bad_price) {
                odd.push_back(std::format("{} in {}", holding->symbol(), account.name()));
            }
        }
    }
    const Money total = portfolio.value();
    const Money by_account = sum(oop::by_account(portfolio));
    const Money by_category = sum(oop::by_category(portfolio, scheme));
    const Money by_tax = sum(oop::by_tax_type(portfolio));

    const bool adds_up = by_holding == total && by_account == total && by_category == total && by_tax == total;
    add(report, "Totals add up the same way by holding, account, label and tax type",
        adds_up ? Verdict::Pass : Verdict::Fail,
        adds_up ? std::format("{} holdings, {} every way", holdings, format_money(total))
                : std::format("holdings {}, accounts {}, labels {}, tax types {}, portfolio {}",
                              format_money(by_holding), format_money(by_account), format_money(by_category),
                              format_money(by_tax), format_money(total)));

    add(report, "Every share count and price is positive", odd.empty() ? Verdict::Pass : Verdict::Warn,
        odd.empty() ? "nothing zero or negative" : joined(odd));
}

void check_engines(AuditReport& report, const oop::Portfolio& portfolio, const oop::CategoryScheme& scheme,
                   const oop::Portfolio* previous) {
    dod::Universe universe = dod::make_universe(scheme);
    std::optional<dod::Snapshot> before;
    if (previous != nullptr) {
        before = dod::from_oop(*previous, universe);
    }
    const dod::Snapshot columns = dod::from_oop(portfolio, universe);

    std::vector<std::string> differences;
    if (dod::total_value(columns) != portfolio.value()) {
        differences.push_back("portfolio total");
    }
    const std::vector<Money> categories = dod::value_by_category(columns, universe);
    const std::vector<oop::Slice> expected_categories = oop::by_category(portfolio, scheme);
    for (std::size_t i = 0; i < expected_categories.size(); ++i) {
        if (i >= categories.size() || categories[i] != expected_categories[i].value) {
            differences.push_back(expected_categories[i].label);
        }
    }
    const std::vector<Money> accounts = dod::value_by_account(columns, universe);
    for (const oop::Slice& slice : oop::by_account(portfolio)) {
        bool matched = false;
        for (std::size_t i = 0; i < universe.account_names.size(); ++i) {
            if (universe.account_names[i] == slice.label) {
                matched = i < accounts.size() && accounts[i] == slice.value;
            }
        }
        if (!matched && slice.value != Money{}) {
            differences.push_back(slice.label);
        }
    }
    add(report, "Both calculation engines agree on the total, every label and every account",
        differences.empty() ? Verdict::Pass : Verdict::Fail,
        differences.empty() ? std::format("{} labels and {} accounts compared", expected_categories.size(),
                                          portfolio.accounts().size())
                            : "they disagree on: " + joined(differences));

    if (previous == nullptr || !before) {
        return;
    }
    const oop::PortfolioDiff expected = oop::diff(*previous, portfolio);
    const dod::Diff actual = dod::diff(*before, columns);
    const bool same = actual.size() == expected.changes.size() && actual.market_total == expected.market_total &&
                      actual.activity_total == expected.activity_total &&
                      actual.unattributed_total == expected.unattributed_total &&
                      actual.old_total == expected.old_total && actual.new_total == expected.new_total;
    add(report, "Both calculation engines agree on what changed", same ? Verdict::Pass : Verdict::Fail,
        same ? std::format("{} changes compared", expected.changes.size())
             : std::format("one engine found {} changes, the other {}", expected.changes.size(), actual.size()));
}

std::string accounts_of(const Comparison& comparison, const oop::ReviewItem& item, bool only_share_changes) {
    std::vector<std::string> names;
    for (std::size_t index : item.parts) {
        const oop::Change& part = comparison.changes.changes[index];
        if (only_share_changes && part.old_shares == part.new_shares) {
            continue;
        }
        if (std::find(names.begin(), names.end(), part.account) == names.end()) {
            names.push_back(part.account);
        }
    }
    std::string text;
    for (std::size_t i = 0; i < names.size(); ++i) {
        text += i == 0 ? " in " : i + 1 == names.size() ? " and " : ", ";
        text += names[i];
    }
    return text;
}

void check_changes(AuditReport& report, const Comparison& comparison, const std::vector<Distribution>& paid) {
    const oop::PortfolioDiff& changes = comparison.changes;
    const Money difference = changes.new_total - changes.old_total;
    const Money explained = changes.market_total + changes.activity_total + changes.unattributed_total;
    Money reviewed;
    Money parts;
    for (const oop::ReviewItem& item : comparison.report.items) {
        reviewed += item.impact;
        for (std::size_t index : item.parts) {
            parts += changes.changes[index].new_value - changes.changes[index].old_value;
        }
    }
    const bool adds_up = explained == difference && reviewed == difference && parts == difference;
    add(report, "The changes add up to the difference between the two snapshots",
        adds_up ? Verdict::Pass : Verdict::Fail,
        adds_up ? std::format("{} across {} securities", format_signed_money(difference),
                              comparison.report.items.size())
                : std::format("snapshots differ by {}, changes total {}, review cards total {}",
                              format_signed_money(difference), format_signed_money(explained),
                              format_signed_money(reviewed)));

    std::vector<std::string> large;
    std::vector<std::string> explained_by_payout;
    for (const oop::ReviewItem& item : comparison.report.items) {
        const oop::Change& total = item.total;
        Money payout;
        std::int64_t reinvested = 0;
        for (const Distribution& distribution : paid) {
            for (std::size_t index : item.parts) {
                if (distribution.symbol == item.symbol &&
                    distribution.account == changes.changes[index].account) {
                    payout += distribution.amount;
                    reinvested += distribution.reinvested_ten_thousandths;
                }
            }
        }
        bool is_explained = false;
        if (total.old_price && total.new_price && total.old_price->ten_thousandths > 0) {
            const std::int64_t before = total.old_price->ten_thousandths;
            const std::int64_t moved = magnitude(total.new_price->ten_thousandths - before);
            const double payout_per_share = total.old_shares && total.old_shares->ten_thousandths > 0
                                                ? payout.cents * 1'000'000.0 / total.old_shares->ten_thousandths
                                                : 0.0;
            const double moved_with_payout =
                std::abs(total.new_price->ten_thousandths + payout_per_share - static_cast<double>(before));
            const bool is_large = moved * 100 >= before * large_price_move_percent;
            if (is_large && moved_with_payout * 100 < static_cast<double>(before) * large_price_move_percent) {
                is_explained = true;
            } else if (is_large) {
                large.push_back(std::format("{}{} price {} to {}", item.symbol, accounts_of(comparison, item, false),
                                            format_price(*total.old_price), format_price(*total.new_price)));
            }
        }
        if (total.kind == oop::ChangeKind::SharesChanged && total.old_shares->ten_thousandths > 0) {
            const std::int64_t before = total.old_shares->ten_thousandths;
            const std::int64_t moved = magnitude(total.new_shares->ten_thousandths - before);
            const std::int64_t bought = magnitude(total.new_shares->ten_thousandths - before - reinvested);
            const bool is_large = moved * 100 >= before * large_share_move_percent;
            if (is_large && bought * 100 < before * large_share_move_percent) {
                is_explained = true;
            } else if (is_large) {
                large.push_back(std::format("{}{} shares {} to {}", item.symbol, accounts_of(comparison, item, true),
                                            format_quantity(*total.old_shares),
                                            format_quantity(*total.new_shares)));
            }
        }
        if (is_explained) {
            explained_by_payout.push_back(std::format("{}{} paid out {}", item.symbol,
                                                      accounts_of(comparison, item, false), format_money(payout)));
        }
    }
    std::string detail = large.empty() ? std::format("nothing{} moved {}% in price or {}% in shares",
                                                     explained_by_payout.empty() ? "" : " else",
                                                     large_price_move_percent, large_share_move_percent)
                                       : joined(large);
    if (!explained_by_payout.empty()) {
        detail += "; allowing for distributions: " + joined(explained_by_payout);
    }
    add(report, "No price or share count moved by an unusual amount", large.empty() ? Verdict::Pass : Verdict::Warn,
        detail);
}

void check_gains(AuditReport& report, const std::filesystem::path& data_dir) {
    const std::string name = "Gains by account, label and holding add up to what the portfolio earned";
    const auto found = gains(data_dir);
    if (!found) {
        add(report, name, Verdict::Warn, found.error());
        return;
    }
    std::vector<std::string> wrong;
    for (std::size_t period = 0; period < found->periods.size(); ++period) {
        Money accounts;
        Money labels;
        Money holdings;
        for (const GainRow& row : found->accounts) {
            accounts += row.gain[period];
        }
        for (const GainRow& row : found->labels) {
            labels += row.gain[period];
        }
        for (const HoldingGain& holding : found->holdings) {
            holdings += holding.row.gain[period];
        }
        const Money earned = found->portfolio_gain[period];
        if (accounts != earned || labels != earned || holdings != earned) {
            wrong.push_back(std::format("{}: earned {}, accounts {}, labels {}, holdings {}",
                                        found->periods[period].name, format_signed_money(earned),
                                        format_signed_money(accounts), format_signed_money(labels),
                                        format_signed_money(holdings)));
        }
    }
    add(report, name, wrong.empty() ? Verdict::Pass : Verdict::Fail,
        !wrong.empty()             ? joined(wrong)
        : found->periods.empty() ? "no period is covered by the history yet"
                                   : std::format("{} periods, {} holdings", found->periods.size(),
                                                 found->holdings.size()));
}

void check_sources(AuditReport& report, const std::filesystem::path& data_dir, const oop::Portfolio& portfolio,
                   Date date) {
    const std::vector<SourceRow> rows = read_sources(data_dir, date);
    if (rows.empty()) {
        add(report, "Each account matches the total its broker reported", Verdict::Warn,
            "this snapshot was saved before broker totals were recorded; sync or import again to record them");
        return;
    }
    std::vector<std::string> wrong;
    std::vector<std::string> stale;
    std::size_t compared = 0;
    for (const SourceRow& row : rows) {
        const oop::Account* account = portfolio.find_account(row.account);
        if (account == nullptr) {
            continue;
        }
        if (row.as_of != format_date(date)) {
            stale.push_back(std::format("{} is carried forward from {}", row.account,
                                        row.as_of.empty() ? "an earlier snapshot" : row.as_of));
        }
        if (!row.reported_total) {
            continue;
        }
        ++compared;
        const Money value = account->value();
        const std::int64_t gap = magnitude((value - *row.reported_total).cents);
        if (gap > allowed_gap_cents(account->holdings().size(), value)) {
            wrong.push_back(std::format("{}: positions add up to {}, {} reported {}", row.account,
                                        format_money(value), row.source, format_money(*row.reported_total)));
        }
    }
    if (!wrong.empty()) {
        add(report, "Each account matches the total its broker reported", Verdict::Fail, joined(wrong));
    } else if (compared == 0) {
        add(report, "Each account matches the total its broker reported", Verdict::Warn,
            "no broker supplied an account total for this snapshot");
    } else {
        add(report, "Each account matches the total its broker reported", Verdict::Pass,
            std::format("{} of {} accounts had a broker total and matched", compared, rows.size()));
    }
    add(report, "Every account was refreshed for this snapshot", stale.empty() ? Verdict::Pass : Verdict::Warn,
        stale.empty() ? "all accounts are as of this snapshot's date" : joined(stale));
}

void check_labels(AuditReport& report, const oop::Portfolio& portfolio) {
    std::vector<std::string> uncategorized;
    std::vector<std::string> unknown_tax;
    for (const oop::Account& account : portfolio.accounts()) {
        if (account.holdings().empty()) {
            continue;
        }
        if (account.tax_type() == TaxType::Unknown) {
            unknown_tax.push_back(account.name());
        }
        for (const std::unique_ptr<oop::Holding>& holding : account.holdings()) {
            if (holding->category() == "Uncategorized") {
                uncategorized.push_back(std::format("{} in {}", holding->symbol(), account.name()));
            }
        }
    }
    add(report, "Every holding has a label", uncategorized.empty() ? Verdict::Pass : Verdict::Warn,
        uncategorized.empty() ? "nothing is Uncategorized" : joined(uncategorized));
    add(report, "Every account has a tax type", unknown_tax.empty() ? Verdict::Pass : Verdict::Warn,
        unknown_tax.empty() ? "no account is marked unknown" : joined(unknown_tax));
}

}

std::string_view to_string(Verdict verdict) {
    switch (verdict) {
    case Verdict::Pass:
        return "pass";
    case Verdict::Warn:
        return "warn";
    case Verdict::Fail:
        return "fail";
    }
    return "fail";
}

std::int64_t allowed_gap_cents(std::size_t holdings, Money total) {
    const std::int64_t rounding = holdings;
    const std::int64_t proportional = magnitude(total.cents) / 20'000;
    return rounding > proportional ? rounding : proportional;
}

std::vector<SourceRow> read_sources(const std::filesystem::path& data_dir, Date snapshot) {
    const std::filesystem::path path = sources_path(data_dir, snapshot);
    if (!std::filesystem::exists(path)) {
        return {};
    }
    const auto table = read_csv(path);
    if (!table) {
        return {};
    }
    const auto columns = table->columns({"account", "source", "reported_total", "as_of"});
    if (!columns) {
        return {};
    }
    const std::vector<std::size_t>& c = *columns;
    std::vector<SourceRow> rows;
    for (const std::vector<std::string>& cells : table->rows) {
        SourceRow row{cells[c[0]], cells[c[1]], std::nullopt, cells[c[3]]};
        if (!cells[c[2]].empty()) {
            const auto total = parse_money(cells[c[2]]);
            if (total) {
                row.reported_total = *total;
            }
        }
        rows.push_back(row);
    }
    return rows;
}

std::expected<void, std::string> write_sources(const std::filesystem::path& data_dir, Date snapshot,
                                               const std::vector<SourceRow>& rows) {
    const std::filesystem::path path = sources_path(data_dir, snapshot);
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    if (error) {
        return std::unexpected(std::format("cannot create {}: {}", path.parent_path().string(), error.message()));
    }
    std::ofstream file{path};
    file << "account,source,reported_total,as_of\n";
    for (const SourceRow& row : rows) {
        file << std::format("{},{},{},{}\n", csv_field(row.account), csv_field(row.source),
                            row.reported_total ? plain_money(*row.reported_total) : "", row.as_of);
    }
    file.close();
    if (!file) {
        return std::unexpected(std::format("cannot write {}", path.string()));
    }
    return {};
}

std::expected<AuditReport, std::string> audit(const std::filesystem::path& data_dir,
                                              const oop::CategoryScheme& scheme, const std::vector<Date>& dates,
                                              Date date) {
    const auto portfolio = oop::read_snapshot(data_dir, scheme, date);
    if (!portfolio) {
        return std::unexpected(portfolio.error());
    }
    const std::optional<Date> previous_date = previous_snapshot(dates, date);
    std::optional<oop::Portfolio> previous;
    if (previous_date) {
        auto loaded = oop::read_snapshot(data_dir, scheme, *previous_date);
        if (!loaded) {
            return std::unexpected(loaded.error());
        }
        previous = std::move(*loaded);
    }

    AuditReport report;
    check_totals(report, *portfolio, scheme);
    check_engines(report, *portfolio, scheme, previous ? &*previous : nullptr);
    if (previous_date) {
        const auto comparison = compare(data_dir, scheme, *previous_date, date);
        if (!comparison) {
            return std::unexpected(comparison.error());
        }
        std::vector<Distribution> paid;
        if (has_history(data_dir)) {
            auto found = distributions(data_dir, *previous_date, date);
            if (found) {
                paid = std::move(*found);
            }
        }
        check_changes(report, *comparison, paid);
    }
    check_sources(report, data_dir, *portfolio, date);
    check_labels(report, *portfolio);
    if (has_history(data_dir)) {
        const auto history = check_history(data_dir);
        const std::string name = "Your transactions reproduce every earlier snapshot";
        if (!history) {
            add(report, name, Verdict::Warn, history.error());
        } else if (history->snapshots_checked == 0) {
            add(report, name, Verdict::Pass, "only one snapshot so far, so there is nothing earlier to rebuild");
        } else if (history->mismatches.empty()) {
            std::string detail =
                std::format("{} transactions rebuild the share counts and cash of {} earlier snapshot{}",
                            history->transactions, history->snapshots_checked,
                            history->snapshots_checked == 1 ? "" : "s");
            if (!history->late_postings.empty()) {
                detail += "; allowing for " + joined(history->late_postings);
            }
            add(report, name, Verdict::Pass, detail);
        } else {
            std::vector<std::string> shown;
            for (std::size_t i = 0; i < history->mismatches.size() && i < 6; ++i) {
                const ShareMismatch& mismatch = history->mismatches[i];
                shown.push_back(std::format("{} {} {}: held {}, rebuilt {}", mismatch.date, mismatch.account,
                                            mismatch.symbol, mismatch.held, mismatch.rebuilt));
            }
            add(report, name, Verdict::Fail,
                std::format("{} do not match; refresh the weekly history, or a snapshot has the wrong date: {}",
                            history->mismatches.size(), joined(shown)));
        }
        if (history) {
            const bool is_complete = history->left_out.empty();
            std::string detail = is_complete ? "no holding is missing from any week"
                                             : "left out of some weeks, which are too low by its value: " +
                                                   joined(history->left_out);
            if (!history->price_fallbacks.empty()) {
                detail += "; with no price near some weeks and held at its nearest traded price: " +
                          joined(history->price_fallbacks);
            }
            add(report, "Every holding is counted in the weekly history",
                is_complete ? Verdict::Pass : Verdict::Warn, detail);
        }
        check_gains(report, data_dir);
    }
    return report;
}

std::expected<Verification, std::string> verify_against(const std::filesystem::path& data_dir,
                                                        const std::filesystem::path& export_path) {
    const auto text = read_text(export_path);
    if (!text) {
        return std::unexpected(text.error());
    }
    const auto exported = broker::parse_export(*text);
    if (!exported) {
        return std::unexpected(exported.error());
    }
    const auto scheme = oop::read_categories(data_dir);
    if (!scheme) {
        return std::unexpected(scheme.error());
    }
    const auto dates = oop::list_snapshots(data_dir);
    if (!dates) {
        return std::unexpected(dates.error());
    }
    if (dates->empty()) {
        return std::unexpected("there is no snapshot to check against");
    }
    Date snapshot_date = dates->front();
    for (Date candidate : *dates) {
        if (candidate <= exported->as_of) {
            snapshot_date = candidate;
        }
    }
    const auto portfolio = oop::read_snapshot(data_dir, *scheme, snapshot_date);
    if (!portfolio) {
        return std::unexpected(portfolio.error());
    }
    const auto accounts = read_csv(data_dir / "accounts.csv");
    if (!accounts) {
        return std::unexpected(accounts.error());
    }
    std::vector<oop::SecurityInfo> securities;
    if (std::filesystem::exists(data_dir / "securities.csv")) {
        const auto loaded = oop::read_securities(data_dir);
        if (!loaded) {
            return std::unexpected(loaded.error());
        }
        securities = *loaded;
    }

    Verification result;
    result.source = exported->source;
    result.file_date = exported->as_of;
    result.snapshot_date = snapshot_date;
    const bool same_day = snapshot_date == exported->as_of;

    for (const broker::Account& source : exported->accounts) {
        const std::string name = oop::resolve_account(*accounts, source.name);
        const oop::Account* account = portfolio->find_account(name);
        if (account == nullptr) {
            result.mismatches.push_back(Mismatch{name, "", "account is not in the snapshot", "missing", "present"});
            continue;
        }
        std::vector<std::string> seen;
        for (const broker::Position& position : source.positions) {
            const std::string reported = position.is_cash ? "CASH" : position.symbol;
            const oop::SecurityInfo* security = oop::find_security(securities, reported);
            const std::string symbol = security != nullptr ? security->symbol : reported;
            seen.push_back(symbol);
            ++result.positions_checked;

            const oop::Holding* holding = account->find(symbol);
            if (holding == nullptr) {
                if (position.market_value != Money{}) {
                    result.mismatches.push_back(Mismatch{name, symbol, "position is not in the snapshot", "missing",
                                                         format_money(position.market_value)});
                }
                continue;
            }
            if (position.shares) {
                if (!holding->shares() || *holding->shares() != *position.shares) {
                    result.mismatches.push_back(
                        Mismatch{name, symbol, "share count differs",
                                 holding->shares() ? format_quantity(*holding->shares()) : "none",
                                 format_quantity(*position.shares)});
                }
            }
            if (same_day && position.price && holding->price() && position.price->ten_thousandths > 0) {
                const std::int64_t file_price = position.price->ten_thousandths;
                const std::int64_t gap = magnitude(holding->price()->ten_thousandths - file_price);
                if (gap * 100 > file_price * loose_price_percent) {
                    result.mismatches.push_back(Mismatch{name, symbol,
                                                         std::format("price differs by more than {}%",
                                                                     loose_price_percent),
                                                         format_price(*holding->price()),
                                                         format_price(*position.price)});
                }
            }
            if (same_day && !position.shares &&
                magnitude((holding->value() - position.market_value).cents) > loose_cash_cents) {
                result.mismatches.push_back(Mismatch{name, symbol, "value differs", format_money(holding->value()),
                                                     format_money(position.market_value)});
            }
        }
        for (const std::unique_ptr<oop::Holding>& holding : account->holdings()) {
            bool found = false;
            for (const std::string& symbol : seen) {
                found = found || symbol == holding->symbol();
            }
            if (!found && holding->value() != Money{}) {
                result.mismatches.push_back(Mismatch{name, holding->symbol(), "position is not in the file",
                                                     format_money(holding->value()), "missing"});
            }
        }
    }
    return result;
}

}
