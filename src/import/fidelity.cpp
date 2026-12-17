#include "import/fidelity.hpp"

#include "core/csv.hpp"

#include <array>
#include <cstddef>
#include <format>

namespace portfolio::fidelity {

namespace {

using broker::Account;
using broker::Export;
using broker::Position;

constexpr std::array<std::string_view, 12> month_names{"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                                       "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

bool is_absent(std::string_view text) {
    return text.empty() || text == "--" || text == "n/a";
}

std::expected<Date, std::string> parse_download_date(std::string_view line) {
    const std::string_view prefix = "Date downloaded ";
    const std::string_view stamp = line.substr(prefix.size());
    const std::size_t first = stamp.find('-');
    const std::size_t second = stamp.find('-', first + 1);
    if (first == std::string_view::npos || second == std::string_view::npos || stamp.size() < second + 5) {
        return std::unexpected(std::format("cannot read the export date from '{}'", line));
    }
    const std::string_view month_name = stamp.substr(0, first);
    const std::string_view day = stamp.substr(first + 1, second - first - 1);
    const std::string_view year = stamp.substr(second + 1, 4);
    for (std::size_t i = 0; i < month_names.size(); ++i) {
        if (month_names[i] == month_name) {
            return parse_date(std::format("{}-{:02}-{:0>2}", year, i + 1, day));
        }
    }
    return std::unexpected(std::format("cannot read the export date from '{}'", line));
}

Account& account_named(std::vector<Account>& accounts, const std::string& name) {
    for (Account& account : accounts) {
        if (account.name == name) {
            return account;
        }
    }
    accounts.push_back(Account{name, "", {}, std::nullopt});
    return accounts.back();
}

}

std::expected<Export, std::string> parse_positions(std::string_view text) {
    const auto parsed = parse_csv_records(text);
    if (!parsed) {
        return std::unexpected(parsed.error());
    }
    const std::vector<std::vector<std::string>>& records = *parsed;
    if (records.empty()) {
        return std::unexpected("the Fidelity export is empty");
    }

    CsvTable header;
    header.header = records[0];
    const auto located = header.columns(
        {"Account name", "Symbol", "Description", "Quantity", "Last price", "Current value", "Cost basis total"});
    if (!located) {
        return std::unexpected("Fidelity export: " + located.error());
    }
    const std::vector<std::size_t>& c = *located;
    std::size_t widest = 0;
    for (std::size_t index : c) {
        if (index > widest) {
            widest = index;
        }
    }

    Export result;
    result.source = "Fidelity";
    bool have_date = false;

    for (std::size_t i = 1; i < records.size(); ++i) {
        const std::vector<std::string>& record = records[i];
        if (record.size() == 1) {
            if (record[0].starts_with("Date downloaded ")) {
                const auto as_of = parse_download_date(record[0]);
                if (!as_of) {
                    return std::unexpected(as_of.error());
                }
                result.as_of = *as_of;
                have_date = true;
            }
            continue;
        }
        if (record.size() <= widest) {
            return std::unexpected(std::format("Fidelity export: row {} is shorter than the header", i));
        }

        Position position;
        position.symbol = record[c[1]];
        position.description = record[c[2]];

        const auto market_value = parse_money(record[c[5]]);
        if (!market_value) {
            return std::unexpected(std::format("{}: current value {}", position.symbol, market_value.error()));
        }
        position.market_value = *market_value;

        if (!is_absent(record[c[3]])) {
            const auto shares = parse_quantity(record[c[3]]);
            if (!shares) {
                return std::unexpected(std::format("{}: quantity {}", position.symbol, shares.error()));
            }
            position.shares = *shares;
        }
        if (!is_absent(record[c[4]])) {
            const auto price = parse_price(record[c[4]]);
            if (!price) {
                return std::unexpected(std::format("{}: price {}", position.symbol, price.error()));
            }
            position.price = *price;
        }
        if (!is_absent(record[c[6]])) {
            const auto cost_basis = parse_money(record[c[6]]);
            if (!cost_basis) {
                return std::unexpected(std::format("{}: cost basis {}", position.symbol, cost_basis.error()));
            }
            position.cost_basis = *cost_basis;
        }
        account_named(result.accounts, record[c[0]]).positions.push_back(position);
    }

    if (!have_date) {
        return std::unexpected("the Fidelity export has no 'Date downloaded' line");
    }
    if (result.accounts.empty()) {
        return std::unexpected("the Fidelity export lists no positions");
    }
    return result;
}

}
