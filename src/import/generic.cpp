#include "import/generic.hpp"

#include "core/csv.hpp"

#include <cstddef>
#include <format>

namespace portfolio::generic {

namespace {

broker::Account& account_named(std::vector<broker::Account>& accounts, const std::string& name) {
    for (broker::Account& account : accounts) {
        if (account.name == name) {
            return account;
        }
    }
    accounts.push_back(broker::Account{name, "", {}, std::nullopt});
    return accounts.back();
}

}

std::expected<broker::Export, std::string> parse_positions(std::string_view text) {
    const auto table = parse_csv(text);
    if (!table) {
        return std::unexpected(table.error());
    }
    const auto columns =
        table->columns({"date", "account", "symbol", "description", "shares", "price", "value", "cost_basis"});
    if (!columns) {
        return std::unexpected("positions file: " + columns.error());
    }
    const std::vector<std::size_t>& c = *columns;
    const auto broker_column = table->column("broker");
    const auto total_column = table->column("account_total");
    if (table->rows.empty()) {
        return std::unexpected("the positions file lists no positions");
    }

    broker::Export result;
    result.source = "positions file";
    for (std::size_t row = 0; row < table->rows.size(); ++row) {
        const std::vector<std::string>& cells = table->rows[row];
        const auto date = parse_date(cells[c[0]]);
        if (!date) {
            return std::unexpected(std::format("positions file line {}: {}", row + 2, date.error()));
        }
        if (row == 0) {
            result.as_of = *date;
        } else if (*date != result.as_of) {
            return std::unexpected(std::format("positions file line {}: every row must carry the same date", row + 2));
        }

        broker::Position position;
        position.symbol = cells[c[2]];
        position.description = cells[c[3]];
        position.is_cash = position.symbol == "CASH";
        const bool has_shares = !cells[c[4]].empty() && !cells[c[5]].empty();

        if (has_shares) {
            const auto shares = parse_quantity(cells[c[4]]);
            const auto price = parse_price(cells[c[5]]);
            if (!shares || !price) {
                return std::unexpected(
                    std::format("positions file line {}: {} has unreadable shares or price", row + 2, position.symbol));
            }
            position.shares = *shares;
            position.price = *price;
            position.market_value = market_value(*shares, *price);
        }
        if (!cells[c[6]].empty()) {
            const auto value = parse_money(cells[c[6]]);
            if (!value) {
                return std::unexpected(
                    std::format("positions file line {}: {} value {}", row + 2, position.symbol, value.error()));
            }
            position.market_value = *value;
        } else if (!has_shares) {
            return std::unexpected(std::format("positions file line {}: {} needs shares and price, or a value",
                                               row + 2, position.symbol));
        }
        if (!cells[c[7]].empty()) {
            const auto cost_basis = parse_money(cells[c[7]]);
            if (!cost_basis) {
                return std::unexpected(std::format("positions file line {}: {} cost basis {}", row + 2,
                                                   position.symbol, cost_basis.error()));
            }
            position.cost_basis = *cost_basis;
        }
        broker::Account& account = account_named(result.accounts, cells[c[1]]);
        if (broker_column && !cells[*broker_column].empty()) {
            account.broker = cells[*broker_column];
        }
        if (total_column && !cells[*total_column].empty() && !account.reported_total) {
            const auto total = parse_money(cells[*total_column]);
            if (!total) {
                return std::unexpected(
                    std::format("positions file line {}: account total {}", row + 2, total.error()));
            }
            account.reported_total = *total;
        }
        account.positions.push_back(position);
    }
    return result;
}

}
