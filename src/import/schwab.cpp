#include "import/schwab.hpp"

#include "core/csv.hpp"

#include <cstddef>
#include <format>

namespace portfolio::schwab {

namespace {

using broker::Account;
using broker::Export;
using broker::Position;

struct Columns {
    std::size_t symbol = 0;
    std::size_t description = 0;
    std::size_t quantity = 0;
    std::size_t price = 0;
    std::size_t market_value = 0;
    std::size_t cost_basis = 0;
    std::size_t widest = 0;
};

bool is_absent(std::string_view text) {
    return text.empty() || text == "--" || text == "N/A";
}

std::expected<std::size_t, std::string> find_column(const std::vector<std::string>& header, std::string_view name) {
    const std::string with_long_name = std::string{name} + " (";
    for (std::size_t i = 0; i < header.size(); ++i) {
        if (header[i] == name || header[i].starts_with(with_long_name)) {
            return i;
        }
    }
    return std::unexpected(std::format("Schwab export has no '{}' column", name));
}

std::expected<Columns, std::string> locate_columns(const std::vector<std::string>& header) {
    const std::string_view names[] = {"Symbol", "Description", "Qty", "Price", "Mkt Val", "Cost Basis"};
    std::size_t found[6] = {};
    std::size_t widest = 0;
    for (std::size_t i = 0; i < 6; ++i) {
        const auto index = find_column(header, names[i]);
        if (!index) {
            return std::unexpected(index.error());
        }
        found[i] = *index;
        if (*index > widest) {
            widest = *index;
        }
    }
    return Columns{found[0], found[1], found[2], found[3], found[4], found[5], widest};
}

std::string clean_account_name(std::string_view label) {
    const std::size_t suffix = label.find(" ...");
    std::string name{label.substr(0, suffix)};
    for (char& c : name) {
        if (c == '_') {
            c = ' ';
        }
    }
    return name;
}

std::expected<Date, std::string> parse_title_date(std::string_view title) {
    const std::size_t comma = title.rfind(", ");
    if (!title.starts_with("Positions for") || comma == std::string_view::npos) {
        return std::unexpected("this does not look like a Schwab positions export");
    }
    const std::string_view date = title.substr(comma + 2);
    const std::size_t first = date.find('/');
    const std::size_t second = date.find('/', first + 1);
    if (first == std::string_view::npos || second == std::string_view::npos) {
        return std::unexpected(std::format("cannot read the export date from '{}'", title));
    }
    const std::string_view month = date.substr(0, first);
    const std::string_view day = date.substr(first + 1, second - first - 1);
    const std::string_view year = date.substr(second + 1);
    return parse_date(std::format("{}-{:0>2}-{:0>2}", year, month, day));
}

std::expected<Position, std::string> parse_position(const std::vector<std::string>& record, const Columns& columns) {
    Position position;
    position.symbol = record[columns.symbol];
    position.is_cash = position.symbol == "Cash & Cash Investments";
    if (!is_absent(record[columns.description])) {
        position.description = record[columns.description];
    }

    const auto market_value = parse_money(record[columns.market_value]);
    if (!market_value) {
        return std::unexpected(std::format("{}: market value {}", position.symbol, market_value.error()));
    }
    position.market_value = *market_value;

    if (!is_absent(record[columns.quantity])) {
        const auto shares = parse_quantity(record[columns.quantity]);
        if (!shares) {
            return std::unexpected(std::format("{}: quantity {}", position.symbol, shares.error()));
        }
        position.shares = *shares;
    }
    if (!is_absent(record[columns.price])) {
        const auto price = parse_price(record[columns.price]);
        if (!price) {
            return std::unexpected(std::format("{}: price {}", position.symbol, price.error()));
        }
        position.price = *price;
    }
    if (!is_absent(record[columns.cost_basis])) {
        const auto cost_basis = parse_money(record[columns.cost_basis]);
        if (!cost_basis) {
            return std::unexpected(std::format("{}: cost basis {}", position.symbol, cost_basis.error()));
        }
        position.cost_basis = *cost_basis;
    }
    return position;
}

}

std::expected<broker::Export, std::string> parse_positions(std::string_view text) {
    const auto parsed = parse_csv_records(text);
    if (!parsed) {
        return std::unexpected(parsed.error());
    }
    const std::vector<std::vector<std::string>>& records = *parsed;
    if (records.empty()) {
        return std::unexpected("the Schwab export is empty");
    }

    const auto as_of = parse_title_date(records[0][0]);
    if (!as_of) {
        return std::unexpected(as_of.error());
    }

    Export result;
    result.source = "Schwab";
    result.as_of = *as_of;
    Columns columns;
    bool have_header = false;

    for (std::size_t i = 1; i < records.size(); ++i) {
        const std::vector<std::string>& record = records[i];
        if (record.size() == 1) {
            result.accounts.push_back(Account{clean_account_name(record[0]), "", {}, std::nullopt});
            have_header = false;
            continue;
        }
        if (result.accounts.empty()) {
            return std::unexpected("the Schwab export has positions before any account name");
        }
        if (!have_header) {
            const auto located = locate_columns(record);
            if (!located) {
                return std::unexpected(located.error());
            }
            columns = *located;
            have_header = true;
            continue;
        }
        Account& account = result.accounts.back();
        if (record.size() <= columns.widest) {
            return std::unexpected(std::format("{}: a row is shorter than its header", account.name));
        }
        const auto position = parse_position(record, columns);
        if (!position) {
            return std::unexpected(std::format("{}: {}", account.name, position.error()));
        }
        if (position->symbol == "Positions Total") {
            account.reported_total = position->market_value;
        } else {
            account.positions.push_back(*position);
        }
    }

    if (result.accounts.empty()) {
        return std::unexpected("the Schwab export lists no accounts");
    }
    return result;
}

}
