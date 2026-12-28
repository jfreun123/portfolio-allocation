#include "app/performance.hpp"

#include "app/comparison.hpp"
#include "app/rebuild.hpp"
#include "app/transactions.hpp"
#include "oop/allocation.hpp"
#include "oop/import.hpp"
#include "oop/loader.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <utility>

namespace portfolio::app {

namespace {

struct Stored {
    oop::CategoryScheme scheme;
    std::vector<oop::Rename> renames;
    MoneyHistory money;
};

double days_from(Date earlier, Date later) {
    return static_cast<double>((std::chrono::sys_days{later} - std::chrono::sys_days{earlier}).count());
}

std::expected<Stored, std::string> read_stored(const std::filesystem::path& data_dir) {
    auto scheme = oop::read_categories(data_dir);
    if (!scheme) {
        return std::unexpected(scheme.error());
    }
    const auto securities = oop::read_securities(data_dir);
    if (!securities) {
        return std::unexpected(securities.error());
    }
    auto money = has_history(data_dir) ? money_history(data_dir) : MoneyHistory{};
    if (!money) {
        return std::unexpected(money.error());
    }
    return Stored{std::move(*scheme), oop::renames_from(*securities), std::move(*money)};
}

std::expected<std::vector<TimelineDate>, std::string> stored_dates(const std::filesystem::path& data_dir, bool include_estimates) {
    const auto real = oop::list_snapshots(data_dir);
    if (!real) {
        return std::unexpected(real.error());
    }
    std::vector<TimelineDate> dates;
    for (const Date date : *real) {
        dates.push_back({date, false});
    }
    if (include_estimates) {
        const auto estimated = oop::list_snapshots(data_dir, "estimates");
        if (!estimated) {
            return std::unexpected(estimated.error());
        }
        for (const Date date : *estimated) {
            if (std::ranges::find(*real, date) == real->end()) {
                dates.push_back({date, true});
            }
        }
    }
    std::ranges::sort(dates);
    return dates;
}

std::expected<std::vector<TimelineDate>, std::string> starting_on(std::vector<TimelineDate> dates, Date from) {
    if (dates.empty() || !(from < dates.back().date)) {
        return std::unexpected("The period has to start before the latest snapshot.");
    }
    std::erase_if(dates, [from](const TimelineDate& point) { return point.date < from; });
    if (dates.front().date != from) {
        dates.insert(dates.begin(), {from, true});
    }
    return dates;
}

std::expected<std::vector<oop::Portfolio>, std::string> read_all(const std::filesystem::path& data_dir, const oop::CategoryScheme& scheme,
                                                                 const std::vector<TimelineDate>& dates, bool is_first_rebuilt) {
    std::vector<oop::Portfolio> found;
    for (const TimelineDate& point : dates) {
        const bool is_rebuilt = is_first_rebuilt && found.empty();
        auto portfolio = is_rebuilt ? portfolio_on(data_dir, point.date)
                                    : oop::read_snapshot(data_dir, scheme, point.date, point.is_estimated ? "estimates" : "snapshots");
        if (!portfolio) {
            return std::unexpected(portfolio.error());
        }
        found.push_back(std::move(*portfolio));
    }
    return found;
}

std::vector<Dimension> split_by_label(const std::vector<oop::Portfolio>& portfolios, const oop::CategoryScheme& scheme) {
    std::vector<Dimension> dimensions = {{"Label", {}}, {"Group", {}}, {"Account", {}}, {"Tax treatment", {}}};
    for (std::size_t index = 0; index < portfolios.size(); ++index) {
        const oop::Portfolio& portfolio = portfolios[index];
        const std::array slices = {oop::by_category(portfolio, scheme), oop::by_group(portfolio, scheme), oop::by_account(portfolio),
                                   oop::by_tax_type(portfolio)};
        for (std::size_t d = 0; d < slices.size(); ++d) {
            std::vector<LabelledValues>& series = dimensions[d].series;
            for (const oop::Slice& slice : slices[d]) {
                auto row = std::ranges::find(series, slice.label, &LabelledValues::label);
                if (row == series.end()) {
                    row = series.insert(series.end(), {slice.label, std::vector<Money>(portfolios.size())});
                }
                row->values[index] += slice.value;
            }
        }
    }
    return dimensions;
}

bool is_covered(const MoneyHistory& money, const TimelineDate& opening) {
    return money.first && (opening.is_estimated || !(opening.date < *money.first));
}

void add_known_flows(Performance& found, std::vector<Deposit>& deposits, std::size_t index, const MoneyHistory& money,
                     const oop::Portfolio& latest) {
    const Date after = found.dates[index - 1].date;
    const Date until = found.dates[index].date;
    for (const MoneyMove& move : money.moves) {
        const oop::Account* account = latest.find_account(move.account);
        const bool is_in_period = after < move.date && !(until < move.date);
        if (!is_in_period || account == nullptr || account->holdings().empty()) {
            continue;
        }
        auto row = std::ranges::find(found.accounts, move.account, &AccountFlows::account);
        if (row == found.accounts.end()) {
            const std::vector<Money> none(found.dates.size());
            row = found.accounts.insert(found.accounts.end(), {move.account, none, none});
        }
        if (move.kind == MoveKind::Deposit) {
            deposits.push_back({move.date, move.amount});
            found.contributed[index] += move.amount;
            row->contributed[index] += move.amount;
        } else {
            found.income[index] += move.amount;
            row->income[index] += move.amount;
        }
    }
    found.price[index] = found.total[index] - found.total[index - 1] - found.contributed[index] - found.income[index];
}

void add_compared_flows(Performance& found, std::vector<Deposit>& deposits, std::size_t index, const EventTotals& flows) {
    found.contributed[index] = flows.contributed();
    found.income[index] = flows.dividends;
    found.price[index] = flows.price;
    found.unclassified[index] = flows.other;
    deposits.push_back({found.dates[index].date, flows.contributed()});
}

void compound(Performance& found) {
    for (std::size_t index = 1; index < found.dates.size(); ++index) {
        const double base = static_cast<double>(found.total[index - 1].cents) + static_cast<double>(found.contributed[index].cents) / 2.0;
        found.period_return[index] = base > 0 ? static_cast<double>(found.earned(index).cents) / base : 0.0;
        found.growth[index] = found.growth[index - 1] * (1.0 + found.period_return[index]);
    }
}

double average_invested(const Performance& found, const std::vector<Deposit>& deposits) {
    if (found.dates.empty()) {
        return 0.0;
    }
    const Date last = found.dates.back().date;
    const double span = days_from(found.dates.front().date, last);
    double weighted = 0.0;
    for (const Deposit& deposit : deposits) {
        weighted += span > 0 ? static_cast<double>(deposit.amount.cents) * days_from(deposit.date, last) / span : 0.0;
    }
    return static_cast<double>(found.total.front().cents) + weighted;
}

std::expected<std::vector<Deposit>, std::string> fill_flows(Performance& found, const std::filesystem::path& data_dir, const Stored& stored,
                                                            const std::vector<oop::Portfolio>& portfolios) {
    std::vector<Deposit> deposits;
    for (std::size_t index = 1; index < found.dates.size(); ++index) {
        if (is_covered(stored.money, found.dates[index - 1])) {
            found.has_exact_flows = true;
            add_known_flows(found, deposits, index, stored.money, portfolios.back());
            continue;
        }
        const bool is_real = !found.dates[index].is_estimated && !found.dates[index - 1].is_estimated;
        const auto reviews = is_real ? oop::read_reviews(data_dir, found.dates[index].date) : std::vector<oop::Review>{};
        if (!reviews) {
            return std::unexpected(reviews.error());
        }
        const Comparison comparison = compare_loaded(portfolios[index - 1], portfolios[index], stored.renames, *reviews);
        add_compared_flows(found, deposits, index, event_totals(comparison));
    }
    return deposits;
}

std::expected<void, std::string> fill_comparisons(Performance& found, const std::filesystem::path& data_dir, const std::vector<Deposit>& deposits) {
    std::vector<Date> dates;
    for (const TimelineDate& point : found.dates) {
        dates.push_back(point.date);
    }
    if (has_benchmarks(data_dir) && !dates.empty()) {
        auto compared = benchmarks(data_dir, dates, found.total.front(), deposits, found.average_invested);
        if (!compared) {
            return std::unexpected(compared.error());
        }
        found.benchmarks = std::move(*compared);
    }
    auto ride = risk(data_dir, dates, found.growth);
    if (!ride) {
        return std::unexpected(ride.error());
    }
    found.risk = std::move(*ride);
    return {};
}

}

std::expected<Performance, std::string> performance(const std::filesystem::path& data_dir, bool include_estimates, std::optional<Date> from) {
    const auto stored = read_stored(data_dir);
    if (!stored) {
        return std::unexpected(stored.error());
    }
    auto dates = stored_dates(data_dir, include_estimates);
    if (!dates) {
        return std::unexpected(dates.error());
    }
    const bool is_first_rebuilt = from && std::ranges::find(*dates, *from, &TimelineDate::date) == dates->end();
    if (from) {
        dates = starting_on(std::move(*dates), *from);
        if (!dates) {
            return std::unexpected(dates.error());
        }
    }
    const auto portfolios = read_all(data_dir, stored->scheme, *dates, is_first_rebuilt);
    if (!portfolios) {
        return std::unexpected(portfolios.error());
    }

    const std::vector<Money> none(dates->size());
    Performance found{.dates = std::move(*dates), .contributed = none, .income = none, .price = none, .unclassified = none};
    found.period_return.assign(none.size(), 0.0);
    found.growth.assign(none.size(), 1.0);
    for (const oop::Portfolio& portfolio : *portfolios) {
        found.total.push_back(portfolio.value());
    }
    found.dimensions = split_by_label(*portfolios, stored->scheme);

    const auto deposits = fill_flows(found, data_dir, *stored, *portfolios);
    if (!deposits) {
        return std::unexpected(deposits.error());
    }
    compound(found);
    found.average_invested = average_invested(found, *deposits);
    Money earned;
    for (std::size_t index = 0; index < found.dates.size(); ++index) {
        earned += found.earned(index);
    }
    found.dollar_return_bp = found.average_invested > 0 ? std::llround(static_cast<double>(earned.cents) / found.average_invested * 10'000) : 0;

    const auto compared = fill_comparisons(found, data_dir, *deposits);
    if (!compared) {
        return std::unexpected(compared.error());
    }
    return found;
}

}
