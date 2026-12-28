#include "app/transactions.hpp"

#include "core/csv.hpp"

#include <cstddef>
#include <format>

namespace portfolio::app {

bool is_deposit(const Transaction& transaction) {
    return transaction.type == "CONTRIBUTION" || transaction.type == "WITHDRAWAL" || transaction.type == "TRANSFER";
}

bool is_income(const Transaction& transaction) {
    return transaction.type == "DIVIDEND" || transaction.type == "INTEREST" ||
           transaction.type == "CAPITAL_GAINS_LONG" || transaction.type == "CAPITAL_GAINS_SHORT" ||
           transaction.type == "SUBSTITUTE_DIVIDEND";
}

bool has_history(const std::filesystem::path& data_dir) {
    return std::filesystem::exists(data_dir / "history" / "transactions.csv");
}

std::expected<std::vector<Transaction>, std::string> read_transactions(const std::filesystem::path& data_dir) {
    const auto table = read_csv(data_dir / "history" / "transactions.csv");
    if (!table) {
        return std::unexpected(table.error());
    }
    const auto columns = table->columns({"date", "account", "symbol", "type", "units", "amount"});
    if (!columns) {
        return std::unexpected("transactions: " + columns.error());
    }
    const std::vector<std::size_t>& c = *columns;
    std::vector<Transaction> transactions;
    for (std::size_t row = 0; row < table->rows.size(); ++row) {
        const std::vector<std::string>& cells = table->rows[row];
        const auto date = parse_date(cells[c[0]]);
        if (!date) {
            return std::unexpected(std::format("transactions line {}: {}", row + 2, date.error()));
        }
        Transaction transaction{*date, cells[c[1]], cells[c[2]], cells[c[3]], 0, Money{}};
        if (!cells[c[4]].empty()) {
            const auto units = parse_quantity(cells[c[4]]);
            if (!units) {
                return std::unexpected(std::format("transactions line {}: units {}", row + 2, units.error()));
            }
            transaction.units = units->ten_thousandths;
            if (transaction.type == "SELL" && transaction.units > 0) {
                transaction.units = -transaction.units;
            }
            if (transaction.type == "BUY" && transaction.units < 0) {
                transaction.units = -transaction.units;
            }
        }
        if (!cells[c[5]].empty()) {
            const auto amount = parse_money(cells[c[5]]);
            if (!amount) {
                return std::unexpected(std::format("transactions line {}: amount {}", row + 2, amount.error()));
            }
            transaction.amount = *amount;
        }
        transactions.push_back(transaction);
    }
    return transactions;
}

std::expected<MoneyHistory, std::string> money_history(const std::filesystem::path& data_dir) {
    const auto transactions = read_transactions(data_dir);
    if (!transactions) {
        return std::unexpected(transactions.error());
    }
    MoneyHistory history;
    for (const Transaction& transaction : *transactions) {
        if (!history.first || transaction.date < *history.first) {
            history.first = transaction.date;
        }
        if (transaction.amount == Money{}) {
            continue;
        }
        if (is_deposit(transaction)) {
            history.moves.push_back(
                MoneyMove{transaction.date, transaction.account, MoveKind::Deposit, transaction.amount});
        } else if (is_income(transaction)) {
            history.moves.push_back(
                MoneyMove{transaction.date, transaction.account, MoveKind::Income, transaction.amount});
        }
    }
    return history;
}

}
