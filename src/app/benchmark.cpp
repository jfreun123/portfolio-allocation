#include "app/benchmark.hpp"

#include "core/csv.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <format>
#include <optional>

namespace portfolio::app {

namespace {

constexpr int stale_days = 10;

struct Close {
    Date date;
    double price = 0.0;
};

struct Fund {
    std::string symbol;
    std::string name;
    std::vector<Close> closes;
};

std::optional<double> price_on(const Fund& fund, Date date) {
    std::optional<double> price;
    for (const Close& close : fund.closes) {
        if (date < close.date) {
            break;
        }
        price = close.price;
    }
    return price;
}

bool is_stale(const Fund& fund, Date date) {
    std::optional<Date> latest;
    for (const Close& close : fund.closes) {
        if (date < close.date) {
            break;
        }
        latest = close.date;
    }
    if (!latest) {
        return true;
    }
    return (std::chrono::sys_days{date} - std::chrono::sys_days{*latest}).count() > stale_days;
}

std::expected<std::vector<Fund>, std::string> read_funds(const std::filesystem::path& data_dir) {
    const auto table = read_csv(data_dir / "history" / "benchmarks.csv");
    if (!table) {
        return std::unexpected(table.error());
    }
    const auto columns = table->columns({"symbol", "name", "date", "price"});
    if (!columns) {
        return std::unexpected("benchmarks: " + columns.error());
    }
    const std::vector<std::size_t>& c = *columns;
    std::vector<Fund> funds;
    for (std::size_t row = 0; row < table->rows.size(); ++row) {
        const std::vector<std::string>& cells = table->rows[row];
        const auto date = parse_date(cells[c[2]]);
        const auto price = parse_price(cells[c[3]]);
        if (!date || !price || price->ten_thousandths <= 0) {
            return std::unexpected(std::format("benchmarks line {} cannot be read", row + 2));
        }
        Fund* fund = nullptr;
        for (Fund& known : funds) {
            if (known.symbol == cells[c[0]]) {
                fund = &known;
            }
        }
        if (fund == nullptr) {
            funds.push_back(Fund{cells[c[0]], cells[c[1]], {}});
            fund = &funds.back();
        }
        fund->closes.push_back(Close{*date, price->ten_thousandths / 10'000.0});
    }
    for (Fund& fund : funds) {
        std::sort(fund.closes.begin(), fund.closes.end(),
                  [](const Close& a, const Close& b) { return a.date < b.date; });
    }
    return funds;
}

double mean(const std::vector<double>& values) {
    double sum = 0.0;
    for (double value : values) {
        sum += value;
    }
    return sum / values.size();
}

double deviation(const std::vector<double>& values) {
    const double average = mean(values);
    double sum = 0.0;
    for (double value : values) {
        sum += (value - average) * (value - average);
    }
    return std::sqrt(sum / (values.size() - 1));
}

std::vector<double> weekly_returns(const std::vector<double>& levels) {
    std::vector<double> returns;
    for (std::size_t index = 1; index < levels.size(); ++index) {
        returns.push_back(levels[index] / levels[index - 1] - 1.0);
    }
    return returns;
}

std::optional<std::vector<double>> prices_on(const Fund& fund, const std::vector<Date>& dates) {
    std::vector<double> prices;
    for (Date date : dates) {
        if (is_stale(fund, date)) {
            return std::nullopt;
        }
        prices.push_back(*price_on(fund, date));
    }
    return prices;
}

std::optional<RiskRow> measure(const std::string& symbol, const std::string& name, const std::vector<double>& levels,
                               const std::vector<double>& risk_free, const std::vector<double>& market_excess) {
    const double weeks_a_year = 52.0;
    const std::vector<double> returns = weekly_returns(levels);
    std::vector<double> excess;
    for (std::size_t week = 0; week < returns.size(); ++week) {
        excess.push_back(returns[week] - risk_free[week]);
    }
    const double spread = deviation(excess);
    const double market_spread = deviation(market_excess);
    if (!(spread > 0.0) || !(market_spread > 0.0)) {
        return std::nullopt;
    }
    const double average = mean(excess);
    const double market_average = mean(market_excess);
    double below = 0.0;
    double together = 0.0;
    for (std::size_t week = 0; week < excess.size(); ++week) {
        const double shortfall = std::min(excess[week], 0.0);
        below += shortfall * shortfall;
        together += (excess[week] - average) * (market_excess[week] - market_average);
    }
    double high = levels.front();
    double worst = 0.0;
    for (double level : levels) {
        high = std::max(high, level);
        worst = std::min(worst, level / high - 1.0);
    }

    RiskRow row;
    row.symbol = symbol;
    row.name = name;
    row.volatility_bp = std::llround(deviation(returns) * std::sqrt(weeks_a_year) * 10'000);
    row.sharpe = std::llround(average / spread * std::sqrt(weeks_a_year) * 100);
    if (below > 0.0) {
        row.sortino = std::llround(average / std::sqrt(below / excess.size()) * std::sqrt(weeks_a_year) * 100);
    }
    row.worst_drop_bp = std::llround(worst * 10'000);
    row.beta = std::llround(together / (excess.size() - 1) / (market_spread * market_spread) * 100);
    return row;
}

}

bool has_benchmarks(const std::filesystem::path& data_dir) {
    return std::filesystem::exists(data_dir / "history" / "benchmarks.csv");
}

std::expected<std::vector<Benchmark>, std::string> benchmarks(const std::filesystem::path& data_dir,
                                                              const std::vector<Date>& dates, Money start,
                                                              const std::vector<Deposit>& deposits,
                                                              double average_invested_cents) {
    std::vector<Benchmark> result;
    if (dates.size() < 2) {
        return result;
    }
    const auto funds = read_funds(data_dir);
    if (!funds) {
        return std::unexpected(funds.error());
    }
    std::vector<Deposit> ordered = deposits;
    std::sort(ordered.begin(), ordered.end(), [](const Deposit& a, const Deposit& b) { return a.date < b.date; });

    for (const Fund& fund : *funds) {
        if (fund.symbol == risk_free_symbol) {
            continue;
        }
        const std::optional<double> first = price_on(fund, dates.front());
        const std::optional<double> last = price_on(fund, dates.back());
        if (!first || !last || is_stale(fund, dates.front()) || is_stale(fund, dates.back())) {
            continue;
        }
        Benchmark benchmark{fund.symbol, fund.name, {}, 0, 0};
        double units = start.cents / *first;
        double deposited = 0.0;
        std::size_t next = 0;
        while (next < ordered.size() && !(dates.front() < ordered[next].date)) {
            ++next;
        }
        benchmark.values.push_back(start);
        for (std::size_t index = 1; index < dates.size(); ++index) {
            while (next < ordered.size() && !(dates[index] < ordered[next].date)) {
                units += ordered[next].amount.cents / *price_on(fund, ordered[next].date);
                deposited += ordered[next].amount.cents;
                ++next;
            }
            benchmark.values.push_back(Money{std::llround(units * *price_on(fund, dates[index]))});
        }
        benchmark.return_bp = std::llround((*last / *first - 1.0) * 10'000);
        const double earned = benchmark.values.back().cents - start.cents - deposited;
        benchmark.dollar_return_bp =
            average_invested_cents > 0 ? std::llround(earned / average_invested_cents * 10'000) : 0;
        result.push_back(std::move(benchmark));
    }
    return result;
}

std::expected<RiskReport, std::string> risk(const std::filesystem::path& data_dir, const std::vector<Date>& dates,
                                            const std::vector<double>& growth) {
    RiskReport report;
    std::vector<Date> fridays;
    std::vector<double> owned;
    for (std::size_t index = 0; index < dates.size(); ++index) {
        const std::chrono::sys_days day{dates[index]};
        if (std::chrono::weekday{day} != std::chrono::Friday) {
            continue;
        }
        if (!fridays.empty() && day - std::chrono::sys_days{fridays.back()} != std::chrono::days{7}) {
            return report;
        }
        fridays.push_back(dates[index]);
        owned.push_back(growth[index]);
    }
    report.weeks = fridays.empty() ? 0 : fridays.size() - 1;
    if (report.weeks < fewest_risk_weeks || !has_benchmarks(data_dir)) {
        return report;
    }
    const auto funds = read_funds(data_dir);
    if (!funds) {
        return std::unexpected(funds.error());
    }
    std::optional<std::vector<double>> bills;
    std::optional<std::vector<double>> market;
    bool has_market = false;
    for (const Fund& fund : *funds) {
        if (fund.symbol == risk_free_symbol) {
            bills = prices_on(fund, fridays);
        } else if (!has_market) {
            market = prices_on(fund, fridays);
            has_market = true;
        }
    }
    if (!bills || !market) {
        return report;
    }
    const std::vector<double> risk_free = weekly_returns(*bills);
    std::vector<double> market_excess = weekly_returns(*market);
    for (std::size_t week = 0; week < market_excess.size(); ++week) {
        market_excess[week] -= risk_free[week];
    }
    const auto owner = measure("", "", owned, risk_free, market_excess);
    if (!owner) {
        return report;
    }
    report.risk_free_bp = std::llround((bills->back() / bills->front() - 1.0) * 10'000);
    report.rows.push_back(*owner);
    for (const Fund& fund : *funds) {
        const auto prices = fund.symbol == risk_free_symbol ? std::nullopt : prices_on(fund, fridays);
        const auto row = prices ? measure(fund.symbol, fund.name, *prices, risk_free, market_excess) : std::nullopt;
        if (row) {
            report.rows.push_back(*row);
        }
    }
    return report;
}

}
