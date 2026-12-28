#include "app/year_facts.hpp"

#include "app/ledger.hpp"
#include "app/rebuild.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>

namespace portfolio::app {

namespace {

std::map<std::string, double> value_by_broker(const oop::Portfolio& portfolio) {
    std::map<std::string, double> values;
    for (const oop::Account& account : portfolio.accounts()) {
        values[account.broker()] += static_cast<double>(account.value().cents);
    }
    return values;
}

}

std::expected<std::vector<YearFacts>, std::string> year_facts(const std::filesystem::path& data_dir) {
    const auto ledger = read_ledger(data_dir);
    if (!ledger) {
        return std::unexpected(ledger.error());
    }
    const Date covered = ledger->covered_from;
    const Date latest = ledger->real_dates.back();
    const auto year_end = [](std::chrono::year year) { return Date{year, std::chrono::December, std::chrono::day{31}}; };

    std::vector<YearFacts> result;
    for (std::chrono::year year = covered.year(); year <= latest.year(); ++year) {
        const Date first = year_end(year - std::chrono::years{1});
        const Date last = std::min(year_end(year), latest);
        if (first < covered) {
            continue;
        }
        std::vector<Date> stops;
        for (std::chrono::sys_days day = std::chrono::sys_days(first) + std::chrono::days{1}; day < std::chrono::sys_days(last);
             day += std::chrono::days{1}) {
            if (std::chrono::weekday{day} == std::chrono::Friday) {
                stops.push_back(Date{day});
            }
        }
        stops.push_back(last);

        auto held = held_on(*ledger, first);
        if (!held) {
            return std::unexpected(held.error());
        }
        YearFacts facts{static_cast<int>(year), last, held->value(), {}, {}, {}};
        std::map<std::string, double> growth;
        Date from = first;
        for (Date stop : stops) {
            auto next = held_on(*ledger, stop);
            if (!next) {
                return std::unexpected(next.error());
            }
            std::map<std::string, double> deposited;
            for (const Transaction& transaction : ledger->transactions) {
                const oop::Account* account = next->find_account(transaction.account);
                if (!is_deposit(transaction) || account == nullptr || !(from < transaction.date) ||
                    stop < transaction.date) {
                    continue;
                }
                deposited[account->broker()] += transaction.amount.cents;
                facts.deposits[account->name()] += transaction.amount;
            }
            const std::map<std::string, double> before = value_by_broker(*held);
            for (const auto& [broker, value] : value_by_broker(*next)) {
                const auto earlier = before.find(broker);
                const double start = earlier == before.end() ? 0.0 : earlier->second;
                const double base = start + deposited[broker] / 2.0;
                double& level = growth.emplace(broker, 1.0).first->second;
                level *= base > 0.0 ? 1.0 + (value - start - deposited[broker]) / base : 1.0;
            }
            facts.closing = next->value();
            *held = std::move(*next);
            from = stop;
        }
        for (const auto& [broker, level] : growth) {
            facts.broker_return_bp[broker] = std::llround((level - 1.0) * 10'000);
        }
        result.push_back(std::move(facts));
    }
    return result;
}

}
