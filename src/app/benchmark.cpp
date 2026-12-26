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

}
