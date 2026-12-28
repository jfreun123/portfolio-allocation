#include "app/gains.hpp"

#include "app/earnings.hpp"
#include "app/ledger.hpp"
#include "app/rebuild.hpp"
#include "oop/allocation.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <map>
#include <memory>

namespace portfolio::app {

namespace {

constexpr double smallest_rate_base_cents = 10'000.0;

void add_cell(std::vector<std::string>& labels, std::vector<std::vector<GainCell>>& cells, const std::string& label,
              std::size_t period, std::size_t periods, double gain, double base) {
    const auto row = static_cast<std::size_t>(std::ranges::find(labels, label) - labels.begin());
    if (row == labels.size()) {
        labels.push_back(label);
        cells.push_back(std::vector<GainCell>(periods));
    }
    cells[row][period].gain += gain;
    cells[row][period].base += base;
}

Date months_before(Date date, int months) {
    const std::chrono::year_month month = std::chrono::year_month{date.year(), date.month()} - std::chrono::months{months};
    const Date same_day{month.year(), month.month(), date.day()};
    if (same_day.ok()) {
        return same_day;
    }
    return Date{std::chrono::sys_days{std::chrono::year_month_day_last{month.year(), month.month() / std::chrono::last}}};
}

GainRow to_row(const std::string& label, Money value, const std::vector<GainCell>& cells) {
    GainRow row{label, value, {}, {}};
    for (const GainCell& cell : cells) {
        row.gain.push_back(Money{std::llround(cell.gain)});
        row.rate_bp.push_back(cell.base >= smallest_rate_base_cents
                                  ? std::optional<std::int64_t>{std::llround(cell.gain / cell.base * 10'000)}
                                  : std::nullopt);
    }
    return row;
}

}

std::expected<GainReport, std::string> gains(const std::filesystem::path& data_dir) {
    const auto ledger = read_ledger(data_dir);
    if (!ledger) {
        return std::unexpected(ledger.error());
    }
    const Date end = ledger->real_dates.back();
    const oop::Portfolio& latest = ledger->real.back();
    const Date covered = ledger->covered_from;

    GainReport report;
    report.to = end;
    const Date last_year_end{end.year() - std::chrono::years{1}, std::chrono::December, std::chrono::day{31}};
    const GainPeriod candidates[] = {{"1 month", months_before(end, 1)},
                                     {"3 months", months_before(end, 3)},
                                     {"6 months", months_before(end, 6)},
                                     {"Year to date", last_year_end},
                                     {"1 year", months_before(end, 12)}};
    for (const GainPeriod& period : candidates) {
        if (!(period.from < covered)) {
            report.periods.push_back(period);
        }
    }

    if (report.periods.empty()) {
        return report;
    }

    std::vector<std::string> account_labels;
    std::vector<std::vector<GainCell>> account_cells;
    std::vector<std::string> category_labels;
    std::vector<std::vector<GainCell>> category_cells;
    std::map<Key, std::vector<GainCell>> holding_cells;
    std::vector<GainCell> total(report.periods.size());
    for (const oop::Account& account : latest.accounts()) {
        if (!account.holdings().empty()) {
            add_cell(account_labels, account_cells, account.name(), 0, report.periods.size(), 0.0, 0.0);
        }
    }
    for (const oop::Category& category : ledger->scheme.categories()) {
        add_cell(category_labels, category_cells, category.name, 0, report.periods.size(), 0.0, 0.0);
    }

    for (std::size_t period = 0; period < report.periods.size(); ++period) {
        const Date from = report.periods[period].from;
        const auto start = held_on(*ledger, from);
        if (!start) {
            return std::unexpected(start.error());
        }
        const Earnings earnings = earned_between(*ledger, *start, latest, from, end);
        report.portfolio_gain.push_back(earnings.without_holdings);
        for (const auto& [key, cell] : earnings.holdings) {
            std::vector<GainCell>& cells = holding_cells[key];
            cells.resize(report.periods.size());
            cells[period] = cell;
            add_cell(account_labels, account_cells, key.first, period, report.periods.size(), cell.gain, cell.base);
            add_cell(category_labels, category_cells, category_of(*ledger, key.second), period,
                     report.periods.size(), cell.gain, cell.base);
            total[period].gain += cell.gain;
            total[period].base += cell.base;
        }
    }

    for (std::size_t row = 0; row < account_labels.size(); ++row) {
        const oop::Account* account = latest.find_account(account_labels[row]);
        report.accounts.push_back(
            to_row(account_labels[row], account != nullptr ? account->value() : Money{}, account_cells[row]));
    }
    const std::vector<oop::Slice> slices = oop::by_category(latest, ledger->scheme);
    for (std::size_t row = 0; row < category_labels.size(); ++row) {
        Money value;
        bool is_used = false;
        for (const oop::Slice& slice : slices) {
            if (slice.label == category_labels[row]) {
                value = slice.value;
            }
        }
        for (const GainCell& cell : category_cells[row]) {
            is_used = is_used || cell.gain != 0.0 || cell.base != 0.0;
        }
        if (is_used || value != Money{}) {
            report.labels.push_back(to_row(category_labels[row], value, category_cells[row]));
        }
    }
    for (const auto& [key, cells] : holding_cells) {
        Money value;
        const oop::Account* account = latest.find_account(key.first);
        for (const std::unique_ptr<oop::Holding>& holding : account->holdings()) {
            if (current_symbol(ledger->securities, holding->symbol()) == key.second) {
                value += holding->value();
            }
        }
        bool is_used = value != Money{};
        for (const GainCell& cell : cells) {
            is_used = is_used || std::llround(cell.gain) != 0;
        }
        if (is_used) {
            report.holdings.push_back(HoldingGain{key.first, category_of(*ledger, key.second),
                                                  to_row(key.second == "CASH" ? "Cash" : key.second, value, cells)});
        }
    }
    report.total = to_row("Everything", latest.value(), total);
    return report;
}

}
