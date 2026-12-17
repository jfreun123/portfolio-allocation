/*
 * Data-oriented engine, part three: the calculations.
 *
 * Each function is a plain loop over the one or two columns it needs.
 * Rollups index straight into a totals array by id, with no searching.
 * diff walks two key-sorted snapshots in step, so it is linear in their
 * combined size.
 *
 * Results match the object-oriented engine exactly; the tests hold the two
 * against each other. Ticker renames are not handled here yet.
 */
#pragma once

#include "core/money.hpp"
#include "dod/snapshot.hpp"
#include "dod/universe.hpp"
#include "oop/diff.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace portfolio::dod {

Money total_value(const Snapshot& snapshot);
std::vector<Money> value_by_category(const Snapshot& snapshot, const Universe& universe);
std::vector<Money> value_by_account(const Snapshot& snapshot, const Universe& universe);
std::vector<Money> value_by_group(const std::vector<Money>& by_category, const Universe& universe);
std::vector<Money> value_by_asset_class(const std::vector<Money>& by_category, const Universe& universe);
std::array<Money, tax_type_count> value_by_tax_type(const std::vector<Money>& by_account, const Universe& universe);

struct Diff {
    Money old_total;
    Money new_total;
    Money market_total;
    Money activity_total;
    Money unattributed_total;
    std::vector<std::uint16_t> account;
    std::vector<std::uint32_t> symbol;
    std::vector<oop::ChangeKind> kind;
    std::vector<std::int64_t> market;
    std::vector<std::int64_t> activity;
    std::vector<std::int64_t> unattributed;

    std::size_t size() const { return account.size(); }
};

Diff diff(const Snapshot& before, const Snapshot& after);

}
