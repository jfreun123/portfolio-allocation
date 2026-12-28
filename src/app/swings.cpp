#include "app/swings.hpp"

#include "app/benchmark.hpp"
#include "app/earnings.hpp"
#include "app/ledger.hpp"
#include "app/rebuild.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>
#include <utility>

namespace portfolio::app {

std::expected<SwingReport, std::string> swings(const std::filesystem::path& data_dir, Date from) {
    const auto ledger = read_ledger(data_dir);
    if (!ledger) {
        return std::unexpected(ledger.error());
    }
    std::chrono::sys_days friday = std::chrono::sys_days(from);
    while (std::chrono::weekday{friday} != std::chrono::Friday) {
        friday += std::chrono::days{1};
    }
    const std::chrono::sys_days last = std::chrono::sys_days(ledger->real_dates.back());

    SwingReport report;
    if (last < friday || static_cast<std::size_t>((last - friday).count() / 7) < fewest_risk_weeks) {
        return report;
    }
    std::vector<double> returns;
    std::map<std::string, std::vector<double>> pieces;
    std::map<std::string, double> money;
    auto start = held_on(*ledger, Date{friday});
    if (!start) {
        return std::unexpected(start.error());
    }
    for (; friday + std::chrono::days{7} <= last; friday += std::chrono::days{7}) {
        const Date next{friday + std::chrono::days{7}};
        auto finish = held_on(*ledger, next);
        if (!finish) {
            return std::unexpected(finish.error());
        }
        const Earnings earnings = earned_between(*ledger, *start, *finish, Date{friday}, next);
        GainCell whole;
        for (const auto& [key, cell] : earnings.holdings) {
            whole.gain += cell.gain;
            whole.base += cell.base;
        }
        if (!(whole.base > 0.0)) {
            return SwingReport{};
        }
        for (const auto& [key, cell] : earnings.holdings) {
            std::vector<double>& piece = pieces[key.second];
            piece.resize(returns.size() + 1, 0.0);
            piece.back() += cell.gain / whole.base;
            money[key.second] += cell.base / whole.base;
        }
        returns.push_back(whole.gain / whole.base);
        *start = std::move(*finish);
    }

    double average = 0.0;
    for (double value : returns) {
        average += value / returns.size();
    }
    double variance = 0.0;
    for (double value : returns) {
        variance += (value - average) * (value - average);
    }
    if (!(variance > 0.0)) {
        return report;
    }
    report.weeks = returns.size();
    std::map<std::string, std::pair<double, double>> labels;
    for (auto& [symbol, piece] : pieces) {
        piece.resize(returns.size(), 0.0);
        double together = 0.0;
        for (std::size_t week = 0; week < returns.size(); ++week) {
            together += piece[week] * (returns[week] - average);
        }
        const double share = together / variance;
        const double held = money[symbol] / returns.size();
        const std::string category = category_of(*ledger, symbol);
        labels[category].first += held;
        labels[category].second += share;
        report.holdings.push_back(SwingShare{category, symbol == "CASH" ? "Cash" : symbol,
                                             std::llround(held * 10'000), std::llround(share * 10'000)});
    }
    for (const auto& [category, shares] : labels) {
        report.labels.push_back(SwingShare{category, category, std::llround(shares.first * 10'000),
                                           std::llround(shares.second * 10'000)});
    }
    const auto biggest_first = [](const SwingShare& a, const SwingShare& b) { return a.swing_bp > b.swing_bp; };
    std::sort(report.labels.begin(), report.labels.end(), biggest_first);
    std::sort(report.holdings.begin(), report.holdings.end(), biggest_first);
    return report;
}

}
