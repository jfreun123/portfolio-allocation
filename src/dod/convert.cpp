#include "dod/convert.hpp"

#include <algorithm>
#include <memory>

namespace portfolio::dod {

namespace {

struct Row {
    std::uint64_t key = 0;
    std::uint16_t account = 0;
    std::uint32_t symbol = 0;
    std::uint16_t category = 0;
    std::int64_t value = 0;
    std::int64_t shares = 0;
    std::int64_t price = 0;
    std::uint8_t by_shares = 0;
};

bool by_key(const Row& a, const Row& b) {
    return a.key < b.key;
}

}

Snapshot from_oop(const oop::Portfolio& portfolio, Universe& universe) {
    std::vector<Row> rows;
    for (const oop::Account& account : portfolio.accounts()) {
        const std::uint16_t account_id = universe.account_id(account.name(), account.tax_type());
        for (const std::unique_ptr<oop::Holding>& holding : account.holdings()) {
            Row row;
            row.account = account_id;
            row.symbol = universe.symbol_id(holding->symbol());
            row.category = universe.category_id(holding->category());
            row.key = make_key(row.account, row.symbol);
            row.value = holding->value().cents;
            if (holding->shares() && holding->price()) {
                row.shares = holding->shares()->ten_thousandths;
                row.price = holding->price()->ten_thousandths;
                row.by_shares = 1;
            }
            rows.push_back(row);
        }
    }
    std::sort(rows.begin(), rows.end(), by_key);

    Snapshot snapshot;
    snapshot.as_of = portfolio.as_of();
    snapshot.key.reserve(rows.size());
    snapshot.account.reserve(rows.size());
    snapshot.symbol.reserve(rows.size());
    snapshot.category.reserve(rows.size());
    snapshot.value.reserve(rows.size());
    snapshot.shares.reserve(rows.size());
    snapshot.price.reserve(rows.size());
    snapshot.by_shares.reserve(rows.size());
    for (const Row& row : rows) {
        snapshot.key.push_back(row.key);
        snapshot.account.push_back(row.account);
        snapshot.symbol.push_back(row.symbol);
        snapshot.category.push_back(row.category);
        snapshot.value.push_back(row.value);
        snapshot.shares.push_back(row.shares);
        snapshot.price.push_back(row.price);
        snapshot.by_shares.push_back(row.by_shares);
    }
    return snapshot;
}

}
