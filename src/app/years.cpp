#include "app/years.hpp"

#include "app/transactions.hpp"
#include "app/year_facts.hpp"
#include "core/csv.hpp"
#include "oop/loader.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <format>
#include <map>
#include <system_error>

namespace portfolio::app {

namespace {

const std::vector<std::string> header = {"year",        "income",  "expenses",  "contribution",
                                         "performance", "outside", "net_worth", "notes"};

std::expected<CsvTable, std::string> read_typed(const std::filesystem::path& data_dir) {
    const std::filesystem::path path = data_dir / "yearly.csv";
    if (!std::filesystem::exists(path)) {
        return CsvTable{header, {}};
    }
    auto table = read_csv(path);
    if (table && table->header != header) {
        return std::unexpected("yearly.csv does not have the expected columns");
    }
    return table;
}

std::expected<int, std::string> parse_year(const std::string& text) {
    const auto day = parse_date(text + "-01-01");
    if (!day) {
        return std::unexpected(std::format("'{}' is not a year", text));
    }
    return static_cast<int>(day->year());
}

std::expected<std::optional<std::int64_t>, std::string> parse_cell(std::string text) {
    std::erase_if(text, [](char c) { return c == ' ' || c == '%'; });
    if (text.empty()) {
        return std::nullopt;
    }
    const auto amount = parse_money(text);
    if (!amount) {
        return std::unexpected(amount.error());
    }
    return amount->cents;
}

}

std::expected<YearReview, std::string> years(const std::filesystem::path& data_dir, const std::string& account) {
    const auto typed = read_typed(data_dir);
    if (!typed) {
        return std::unexpected(typed.error());
    }
    std::map<int, YearRow> rows;
    for (const std::vector<std::string>& cells : typed->rows) {
        const auto year = parse_year(cells[0]);
        if (!year) {
            return std::unexpected("yearly.csv: " + year.error());
        }
        YearRow& row = rows[*year];
        row.year = *year;
        YearFigure* figures[] = {&row.income,      &row.expenses, &row.contribution, &row.performance_bp,
                                 &row.outside, &row.net_worth};
        for (std::size_t i = 0; i < std::size(figures); ++i) {
            const auto value = parse_cell(cells[i + 1]);
            if (!value) {
                return std::unexpected(std::format("yearly.csv, {}: {}", *year, value.error()));
            }
            figures[i]->typed = *value;
        }
        row.notes = cells.back();
    }

    YearReview review;
    const auto dates = oop::list_snapshots(data_dir);
    if (!dates) {
        return std::unexpected(dates.error());
    }
    if (!dates->empty()) {
        const auto scheme = oop::read_categories(data_dir);
        if (!scheme) {
            return std::unexpected(scheme.error());
        }
        const auto latest = oop::read_snapshot(data_dir, *scheme, dates->back());
        if (!latest) {
            return std::unexpected(latest.error());
        }
        const oop::Account* chosen = nullptr;
        for (const oop::Account& candidate : latest->accounts()) {
            if (candidate.tax_type() != TaxType::Taxable) {
                continue;
            }
            review.accounts.push_back(candidate.name());
            const bool is_asked = candidate.name() == account;
            const bool was_asked = chosen != nullptr && chosen->name() == account;
            if (is_asked || (!was_asked && (chosen == nullptr || chosen->value() < candidate.value()))) {
                chosen = &candidate;
            }
        }
        if (chosen != nullptr) {
            review.account = account == all_taxable ? std::string{all_taxable} : chosen->name();
            review.broker = chosen->broker();
        }
        const int this_year = static_cast<int>(dates->back().year());
        rows[this_year].year = this_year;
    }

    if (!dates->empty() && has_history(data_dir)) {
        const auto facts = year_facts(data_dir);
        if (!facts) {
            return std::unexpected(facts.error());
        }
        for (const YearFacts& fact : *facts) {
            YearRow& row = rows[fact.year];
            row.year = fact.year;
            row.filled_through = fact.through;
            row.net_worth.filled = fact.closing.cents;
            const auto before = rows.find(fact.year - 1);
            if (before != rows.end() && !before->second.net_worth.filled) {
                before->second.net_worth.filled = fact.opening.cents;
            }
            if (review.account.empty()) {
                continue;
            }
            std::int64_t deposits = 0;
            for (const auto& [name, amount] : fact.deposits) {
                const bool is_counted = review.account == all_taxable
                                            ? std::find(review.accounts.begin(), review.accounts.end(), name) !=
                                                  review.accounts.end()
                                            : name == review.account;
                deposits += is_counted ? amount.cents : 0;
            }
            row.contribution.filled = deposits;
            const auto found = fact.broker_return_bp.find(review.broker);
            if (found != fact.broker_return_bp.end()) {
                row.performance_bp.filled = found->second;
            }
        }
    }

    for (auto& [year, row] : rows) {
        if (row.net_worth.filled) {
            *row.net_worth.filled += row.outside.typed.value_or(0);
        }
        const auto before = rows.find(year - 1);
        if (before != rows.end() && row.net_worth.shown() && before->second.net_worth.shown()) {
            const std::int64_t earlier = *before->second.net_worth.shown();
            row.change = *row.net_worth.shown() - earlier;
            if (earlier > 0) {
                row.change_bp = std::llround(static_cast<double>(*row.change) / earlier * 10'000);
            }
        }
        review.rows.push_back(row);
    }
    return review;
}

std::expected<void, std::string> set_year(const std::filesystem::path& data_dir, int year, const std::string& field,
                                          const std::string& value) {
    auto table = read_typed(data_dir);
    if (!table) {
        return std::unexpected(table.error());
    }
    const std::string name = std::format("{:04}", year);
    if (const auto valid = parse_year(name); !valid) {
        return std::unexpected(valid.error());
    }
    const auto column = static_cast<std::size_t>(std::ranges::find(header, field) - header.begin());
    if (column == 0 || column == header.size()) {
        return std::unexpected(std::format("there is no yearly figure called '{}'", field));
    }
    std::string stored = value;
    if (field != "notes") {
        const auto amount = parse_cell(value);
        if (!amount) {
            return std::unexpected(amount.error());
        }
        stored = *amount ? plain_money(Money{**amount}) : "";
    }

    auto row = std::find_if(table->rows.begin(), table->rows.end(),
                            [&](const std::vector<std::string>& cells) { return cells[0] == name; });
    if (row == table->rows.end()) {
        table->rows.push_back(std::vector<std::string>(header.size()));
        row = table->rows.end() - 1;
        row->front() = name;
    }
    (*row)[column] = stored;
    std::erase_if(table->rows, [](const std::vector<std::string>& cells) {
        return std::all_of(cells.begin() + 1, cells.end(), [](const std::string& cell) { return cell.empty(); });
    });
    std::sort(table->rows.begin(), table->rows.end());

    const std::filesystem::path pending = data_dir / "yearly.pending";
    if (const auto written = write_csv(pending, *table); !written) {
        return written;
    }
    std::error_code error;
    std::filesystem::rename(pending, data_dir / "yearly.csv", error);
    if (error) {
        return std::unexpected(std::format("cannot save yearly.csv: {}", error.message()));
    }
    return {};
}

}
