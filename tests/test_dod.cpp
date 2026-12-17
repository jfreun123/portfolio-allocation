#include "core/date.hpp"
#include "dod/convert.hpp"
#include "dod/ops.hpp"
#include "oop/allocation.hpp"
#include "oop/diff.hpp"
#include "synthetic/generate.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

using namespace portfolio;

namespace {

struct World {
    synthetic::Spec spec;
    oop::CategoryScheme scheme;
    oop::Portfolio before;
    oop::Portfolio after;
    dod::Universe universe;
    dod::Snapshot before_columns;
    dod::Snapshot after_columns;
};

World make_world(const synthetic::Spec& spec) {
    oop::CategoryScheme scheme = synthetic::make_scheme(spec);
    oop::Portfolio before = synthetic::make_portfolio(spec, scheme, parse_date("2026-01-01").value(), 0);
    oop::Portfolio after = synthetic::make_portfolio(spec, scheme, parse_date("2026-02-01").value(), 1);
    dod::Universe universe = dod::make_universe(scheme);
    dod::Snapshot before_columns = dod::from_oop(before, universe);
    dod::Snapshot after_columns = dod::from_oop(after, universe);
    return World{spec, std::move(scheme), std::move(before), std::move(after), std::move(universe),
                 std::move(before_columns), std::move(after_columns)};
}

const oop::Change* find_change(const oop::PortfolioDiff& changes, const std::string& account,
                               const std::string& symbol) {
    for (const oop::Change& change : changes.changes) {
        if (change.account == account && change.symbol == symbol) {
            return &change;
        }
    }
    return nullptr;
}

}

TEST_CASE("both engines agree on totals and rollups") {
    const World world = make_world(synthetic::Spec{.accounts = 7, .holdings_per_account = 120, .symbols = 300});
    const dod::Snapshot& columns = world.after_columns;
    const dod::Universe& universe = world.universe;

    CHECK(columns.size() > 800);
    CHECK(dod::total_value(columns) == world.after.value());

    const std::vector<Money> by_category = dod::value_by_category(columns, universe);
    const std::vector<oop::Slice> expected_category = oop::by_category(world.after, world.scheme);
    REQUIRE(by_category.size() == expected_category.size());
    for (std::size_t i = 0; i < by_category.size(); ++i) {
        CHECK(universe.category_names[i] == expected_category[i].label);
        CHECK(by_category[i] == expected_category[i].value);
    }

    const std::vector<Money> by_group = dod::value_by_group(by_category, universe);
    const std::vector<oop::Slice> expected_group = oop::by_group(world.after, world.scheme);
    REQUIRE(by_group.size() == expected_group.size());
    for (std::size_t i = 0; i < by_group.size(); ++i) {
        CHECK(universe.group_names[i] == expected_group[i].label);
        CHECK(by_group[i] == expected_group[i].value);
    }

    const std::vector<Money> by_class = dod::value_by_asset_class(by_category, universe);
    const std::vector<oop::Slice> expected_class = oop::by_asset_class(world.after, world.scheme);
    REQUIRE(by_class.size() == expected_class.size());
    CHECK(by_class[0] == expected_class[0].value);

    const std::vector<Money> by_account = dod::value_by_account(columns, universe);
    const std::vector<oop::Slice> expected_account = oop::by_account(world.after);
    REQUIRE(by_account.size() == expected_account.size());
    for (std::size_t i = 0; i < by_account.size(); ++i) {
        CHECK(universe.account_names[i] == expected_account[i].label);
        CHECK(by_account[i] == expected_account[i].value);
    }

    const auto by_tax = dod::value_by_tax_type(by_account, universe);
    for (const oop::Slice& slice : oop::by_tax_type(world.after)) {
        const TaxType tax_type = parse_tax_type(slice.label).value();
        CHECK(by_tax[std::to_underlying(tax_type)] == slice.value);
    }
}

TEST_CASE("both engines agree on every change") {
    const World world = make_world(synthetic::Spec{.accounts = 7, .holdings_per_account = 120, .symbols = 300});
    const oop::PortfolioDiff expected = oop::diff(world.before, world.after);
    const dod::Diff actual = dod::diff(world.before_columns, world.after_columns);

    CHECK(actual.old_total == expected.old_total);
    CHECK(actual.new_total == expected.new_total);
    CHECK(actual.market_total == expected.market_total);
    CHECK(actual.activity_total == expected.activity_total);
    CHECK(actual.unattributed_total == expected.unattributed_total);
    REQUIRE(actual.size() == expected.changes.size());

    bool seen[5] = {};
    for (std::size_t i = 0; i < actual.size(); ++i) {
        const std::string& account = world.universe.account_names[actual.account[i]];
        const std::string& symbol = world.universe.symbols[actual.symbol[i]];
        const oop::Change* change = find_change(expected, account, symbol);
        REQUIRE(change != nullptr);
        CHECK(actual.kind[i] == change->kind);
        CHECK(actual.market[i] == change->market_effect.cents);
        CHECK(actual.activity[i] == change->activity_effect.cents);
        CHECK(actual.unattributed[i] == change->unattributed_effect.cents);
        seen[std::to_underlying(actual.kind[i])] = true;
    }
    for (bool kind_seen : seen) {
        CHECK(kind_seen);
    }
}

TEST_CASE("a snapshot compared with itself has no changes") {
    const World world = make_world(synthetic::Spec{.accounts = 3, .holdings_per_account = 40, .symbols = 100});
    const dod::Diff same = dod::diff(world.before_columns, world.before_columns);
    CHECK(same.size() == 0);
    CHECK(same.market_total == Money{0});
}

TEST_CASE("snapshot rows are sorted by key") {
    const World world = make_world(synthetic::Spec{.accounts = 5, .holdings_per_account = 60, .symbols = 200});
    const dod::Snapshot& columns = world.before_columns;
    for (std::size_t i = 1; i < columns.size(); ++i) {
        CHECK(columns.key[i - 1] < columns.key[i]);
    }
}
