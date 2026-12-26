/*
 * Estimated weekly snapshots for the gaps between real ones.
 *
 * Inputs, both written by a front end into the data directory:
 *   history/transactions.csv   date, account, symbol, type, units, amount
 *   history/prices.csv         symbol, date, price
 *
 * For every Friday from a start date to the latest real snapshot, holdings
 * are rebuilt by starting from the latest real snapshot and undoing each
 * transaction after that Friday: its units come back off the
 * share count and its amount comes back off the account's cash (for accounts
 * that hold cash at all). Units and amounts are taken with the signs the
 * source reports. A symbol that has since been renamed is carried under its
 * current name. Each position is priced at the latest public price on or
 * before the Friday; failing that at the price implied by the owner's own
 * nearest transaction in it (amount divided by units, ignoring transactions
 * of under a fifth of a share, whose rounding makes the quotient unreliable); failing that by a
 * straight line between the prices in the real snapshots either side. Results go to estimates/YYYY-MM-DD.csv, in the same
 * format as real snapshots but never mixed with them: reviews and accuracy
 * checks only ever see real snapshots.
 *
 * Three things that brokers do are recognised without any setup:
 *   - A code in the transactions that is not a held symbol (retirement plans
 *     report funds under internal codes) is matched to the one holding in
 *     that account whose price it always traded at and whose share count its
 *     units add up to. The match is saved to securities.csv as an
 *     import_symbol so later imports know it too.
 *   - A fund exchanged into another on the same day for the same amount (a
 *     plan changing its line-up) takes its successor's label.
 *   - A symbol that only ever trades at exactly $1.00 a unit and is not a
 *     holding (a cash sweep) is treated as cash.
 * Each is reported in the result's notes.
 *
 * money_history reads the same transactions for what the owner paid in and
 * what the holdings paid out: deposits and withdrawals (contributions,
 * withdrawals and transfers, so a move between two tracked accounts nets to
 * nothing) and income (dividends, interest and capital-gain distributions,
 * reinvested or not). With those exact, the change in value over any period
 * splits into money put in, income received, and the remainder, which is
 * price movement net of fees.
 *
 * As a check on the transaction history, each earlier real snapshot is also
 * rebuilt the same way; any share count or cash balance that does not come
 * back to what was actually held is reported as a mismatch. Holdings a
 * snapshot records only by value are not compared. A snapshot can be taken
 * before the broker has posted that day's transactions (a reinvested
 * distribution often lands overnight): when a difference is exactly the
 * transactions dated the snapshot's own day, it is reported as a late posting
 * instead of a mismatch.
 *
 * gains answers "what did each account and each label earn" over the last
 * month, three months, six months, year to date (from the close of 31
 * December) and year, for as far back as the history reaches. Estimates begin
 * on the first Friday of the history, so it is taken to reach up to six days
 * further back than the first of them. Each position's gain is its value at the end, less its value at
 * the start, less the money that went into it: purchases, exchanges in and
 * plan contributions count in, sales and exchanges out count out, and cash
 * it paid (dividends, interest, distributions) or was charged counts as
 * taken out. A fee paid in shares is simply a loss. What an account earned
 * that no position explains (interest on cash, cash fees) is the gain of its
 * cash. The rows therefore add up to exactly what the whole portfolio earned.
 * The rate divides a gain by the money that was in: the starting value plus
 * each amount put in, counted for the part of the period it was there. It is
 * left out when that is under $100. holdings gives the same figures for each
 * position, and one Cash row per account, so the holdings of an account or of
 * a label add up to its row. portfolio_gain is what the whole portfolio
 * earned worked out without looking at any holding (change in value less
 * deposits), for the audit to hold the rows to.
 *
 * portfolio_on is what was held on one date: the real snapshot if there is
 * one, otherwise rebuilt the same way as a week. gains starts each period
 * from it, so anything else that does starts from the same value.
 *
 * swings splits how much the whole portfolio's weekly return varied between
 * the holdings and labels that made it vary. Each Friday-to-Friday return is
 * the sum of what every holding earned that week divided by all the money
 * that was in, so a holding's share is the covariance of its piece with the
 * whole, divided by the variance of the whole. The shares add up to 100%; a
 * negative one steadied the portfolio. money_bp is the average part of the
 * money that was in it. A symbol held in several accounts is one row. The
 * report is empty for fewer than fewest_risk_weeks (benchmark.hpp) weeks.
 *
 * year_facts gives, for every calendar year the history covers from its first
 * day, what the yearly review (years.hpp) fills in: value at the close of the
 * year before and at the year's end or the latest snapshot, deposits by
 * account, and each broker's time-weighted return.
 *
 * distributions lists what each holding paid between two dates: the cash
 * amount, and the units it bought back when it was reinvested.
 *
 * unpriced in HistoryCheck names holdings the weekly history has to leave
 * out, and price_fallbacks those held at a price from far away in time.
 */
#pragma once

#include "core/date.hpp"
#include "core/money.hpp"
#include "oop/portfolio.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace portfolio::app {

struct ShareMismatch {
    std::string date;
    std::string account;
    std::string symbol;
    std::string held;
    std::string rebuilt;
};

struct EstimateResult {
    std::size_t weeks = 0;
    std::string first;
    std::string last;
    std::size_t transactions = 0;
    std::vector<std::string> notes;
    std::vector<ShareMismatch> mismatches;
};

enum class MoveKind { Deposit, Income };

struct MoneyMove {
    Date date;
    std::string account;
    MoveKind kind = MoveKind::Deposit;
    Money amount;
};

struct MoneyHistory {
    std::optional<Date> first;
    std::vector<MoneyMove> moves;
};

struct HistoryCheck {
    std::size_t transactions = 0;
    std::size_t snapshots_checked = 0;
    std::vector<ShareMismatch> mismatches;
    std::vector<std::string> late_postings;
    std::vector<std::string> left_out;
    std::vector<std::string> price_fallbacks;
};

struct GainPeriod {
    std::string name;
    Date from;
};

struct GainRow {
    std::string label;
    Money value;
    std::vector<Money> gain;
    std::vector<std::optional<std::int64_t>> rate_bp;
};

struct HoldingGain {
    std::string account;
    std::string category;
    GainRow row;
};

struct Distribution {
    std::string account;
    std::string symbol;
    Money amount;
    std::int64_t reinvested_ten_thousandths = 0;
};

struct GainReport {
    Date to;
    std::vector<GainPeriod> periods;
    std::vector<GainRow> accounts;
    std::vector<GainRow> labels;
    std::vector<HoldingGain> holdings;
    std::vector<Money> portfolio_gain;
    GainRow total;
};

struct SwingShare {
    std::string category;
    std::string label;
    std::int64_t money_bp = 0;
    std::int64_t swing_bp = 0;
};

struct SwingReport {
    std::size_t weeks = 0;
    std::vector<SwingShare> labels;
    std::vector<SwingShare> holdings;
};

struct YearFacts {
    int year = 0;
    Date through;
    Money opening;
    Money closing;
    std::map<std::string, Money> deposits;
    std::map<std::string, std::int64_t> broker_return_bp;
};

bool has_history(const std::filesystem::path& data_dir);
std::expected<GainReport, std::string> gains(const std::filesystem::path& data_dir);
std::expected<std::vector<YearFacts>, std::string> year_facts(const std::filesystem::path& data_dir);
std::expected<SwingReport, std::string> swings(const std::filesystem::path& data_dir, Date from);
std::expected<oop::Portfolio, std::string> portfolio_on(const std::filesystem::path& data_dir, Date date);
std::expected<std::vector<Distribution>, std::string> distributions(const std::filesystem::path& data_dir, Date from,
                                                                    Date to);
std::expected<MoneyHistory, std::string> money_history(const std::filesystem::path& data_dir);
std::expected<HistoryCheck, std::string> check_history(const std::filesystem::path& data_dir);
std::expected<EstimateResult, std::string> build_estimates(const std::filesystem::path& data_dir, Date start);

}
