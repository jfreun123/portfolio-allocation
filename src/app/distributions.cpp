#include "app/distributions.hpp"

#include "app/ledger.hpp"

#include <map>

namespace portfolio::app {

std::expected<std::vector<Distribution>, std::string> distributions(const std::filesystem::path& data_dir, Date from,
                                                                    Date to) {
    const auto ledger = read_ledger(data_dir);
    if (!ledger) {
        return std::unexpected(ledger.error());
    }
    std::map<Key, Distribution> found;
    for (const Transaction& paid : ledger->transactions) {
        if (!is_income(paid) || paid.symbol.empty() || !(from < paid.date) || to < paid.date) {
            continue;
        }
        Distribution& distribution = found[{paid.account, paid.symbol}];
        distribution.account = paid.account;
        distribution.symbol = paid.symbol;
        distribution.amount += paid.amount;
        distribution.reinvested_ten_thousandths += paid.units;
        for (const Transaction& bought : ledger->transactions) {
            if (paid.units == 0 && bought.type == "BUY" && bought.date == paid.date &&
                bought.account == paid.account && bought.symbol == paid.symbol &&
                bought.amount.cents == -paid.amount.cents) {
                distribution.reinvested_ten_thousandths += bought.units;
                break;
            }
        }
    }
    std::vector<Distribution> result;
    for (const auto& [key, distribution] : found) {
        result.push_back(distribution);
    }
    return result;
}

}
