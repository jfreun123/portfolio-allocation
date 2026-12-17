/*
 * Data-oriented engine, part two: one array per field.
 *
 * A Snapshot is a struct of arrays. Row i across every column describes one
 * holding. Rows are sorted by key, which packs the account id above the
 * symbol id, so two snapshots can be compared with a single forward pass.
 *
 * Only what the calculations read lives here. Names, notes and cost basis
 * stay behind in the Universe or the object model: the cold data is kept
 * out of the cache lines the hot loops walk.
 *
 * value is stored for every row, already multiplied out for share positions,
 * so totals and rollups read one column and do no arithmetic per holding
 * beyond the add.
 */
#pragma once

#include "core/date.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace portfolio::dod {

struct Snapshot {
    Date as_of;
    std::vector<std::uint64_t> key;
    std::vector<std::uint16_t> account;
    std::vector<std::uint32_t> symbol;
    std::vector<std::uint16_t> category;
    std::vector<std::int64_t> value;
    std::vector<std::int64_t> shares;
    std::vector<std::int64_t> price;
    std::vector<std::uint8_t> by_shares;

    std::size_t size() const { return key.size(); }
};

constexpr std::uint64_t make_key(std::uint16_t account, std::uint32_t symbol) {
    std::uint64_t key = account;
    key <<= 32;
    return key | symbol;
}

}
