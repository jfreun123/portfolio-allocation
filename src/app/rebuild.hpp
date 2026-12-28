/*
 * What was held on any date, worked out backwards from the latest real snapshot.
 *
 * balances_on undoes each transaction after the date: its units come back off the
 * share count and its amount comes back off the account's cash, for accounts that
 * hold cash at all. rebuild_on prices what is left, and adds to notes anything it had
 * to leave out or guess.
 *
 * held_on is the real snapshot if there is one for that date, otherwise rebuilt.
 * portfolio_on is the same for a caller without a ledger. gains starts each period
 * from it, so anything else that does starts from the same value.
 */
#pragma once

#include "app/ledger.hpp"
#include "oop/portfolio.hpp"

#include <expected>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace portfolio::app {

struct HeldShares {
    std::string name;
    std::int64_t shares = 0;
};

struct Balances {
    std::map<Key, HeldShares> shares;
    std::map<std::string, Money> cash;
    std::map<Key, Money> fixed;
};

Balances balances_in(const Ledger& ledger, const oop::Portfolio& portfolio);
Balances balances_on(const Ledger& ledger, Date target);
std::expected<oop::Portfolio, std::string> rebuild_on(const Ledger& ledger, Date target, std::vector<std::string>& notes);
std::expected<oop::Portfolio, std::string> held_on(const Ledger& ledger, Date date);
std::expected<oop::Portfolio, std::string> portfolio_on(const std::filesystem::path& data_dir, Date date);

}
