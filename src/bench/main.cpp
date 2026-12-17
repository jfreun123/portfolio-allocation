/*
 * Times the object-oriented engine against the data-oriented one on a
 * synthetic portfolio and checks that they produce the same answers.
 *
 *   portfolio_bench [accounts] [holdings_per_account]
 *
 * Each measurement is the fastest of several repeats. The "ns per holding"
 * column makes runs of different sizes comparable.
 */
#include "core/date.hpp"
#include "core/money.hpp"
#include "dod/convert.hpp"
#include "dod/ops.hpp"
#include "oop/allocation.hpp"
#include "oop/diff.hpp"
#include "synthetic/generate.hpp"

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <print>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace portfolio;
using Clock = std::chrono::steady_clock;

template <typename Work>
double fastest_nanoseconds(Work work) {
    double fastest = 0;
    Clock::duration spent{};
    int runs = 0;
    while (runs < 5 || (spent < std::chrono::milliseconds{300} && runs < 2000)) {
        const Clock::time_point start = Clock::now();
        work();
        const Clock::duration elapsed = Clock::now() - start;
        const double nanoseconds = std::chrono::duration<double, std::nano>(elapsed).count();
        if (runs == 0 || nanoseconds < fastest) {
            fastest = nanoseconds;
        }
        spent += elapsed;
        ++runs;
    }
    return fastest;
}

void report(std::string_view name, double oop_ns, double dod_ns, std::size_t holdings, bool agree) {
    std::println("  {:<22}{:>14.1f}{:>14.1f}{:>12.2f}{:>12.2f}{:>10.0f}x  {}", name, oop_ns / 1000.0, dod_ns / 1000.0,
                 oop_ns / holdings, dod_ns / holdings, oop_ns / dod_ns, agree ? "same answer" : "ANSWERS DIFFER");
}

}

int main(int argc, char** argv) {
    synthetic::Spec spec;
    if (argc > 1) {
        spec.accounts = std::strtoull(argv[1], nullptr, 10);
    }
    if (argc > 2) {
        spec.holdings_per_account = std::strtoull(argv[2], nullptr, 10);
    }
    if (spec.symbols < spec.holdings_per_account * 2) {
        spec.symbols = spec.holdings_per_account * 2;
    }

    const oop::CategoryScheme scheme = synthetic::make_scheme(spec);
    const oop::Portfolio before = synthetic::make_portfolio(spec, scheme, parse_date("2026-01-01").value(), 0);
    const oop::Portfolio after = synthetic::make_portfolio(spec, scheme, parse_date("2026-02-01").value(), 1);
    dod::Universe universe = dod::make_universe(scheme);
    const dod::Snapshot before_columns = dod::from_oop(before, universe);
    const dod::Snapshot after_columns = dod::from_oop(after, universe);
    const std::size_t holdings = after_columns.size();

    std::println("{} accounts, {} holdings", spec.accounts, holdings);
    std::println("  {:<22}{:>14}{:>14}{:>12}{:>12}{:>11}", "", "OOP (us)", "DOD (us)", "OOP ns/h", "DOD ns/h",
                 "speedup");

    Money oop_total;
    Money dod_total;
    const double oop_total_ns = fastest_nanoseconds([&] { oop_total = after.value(); });
    const double dod_total_ns = fastest_nanoseconds([&] { dod_total = dod::total_value(after_columns); });
    report("total value", oop_total_ns, dod_total_ns, holdings, oop_total == dod_total);

    std::vector<oop::Slice> oop_categories;
    std::vector<Money> dod_categories;
    const double oop_category_ns = fastest_nanoseconds([&] { oop_categories = oop::by_category(after, scheme); });
    const double dod_category_ns =
        fastest_nanoseconds([&] { dod_categories = dod::value_by_category(after_columns, universe); });
    bool categories_agree = oop_categories.size() == dod_categories.size();
    for (std::size_t i = 0; categories_agree && i < dod_categories.size(); ++i) {
        categories_agree = oop_categories[i].value == dod_categories[i];
    }
    report("rollup by category", oop_category_ns, dod_category_ns, holdings, categories_agree);

    oop::PortfolioDiff oop_diff;
    dod::Diff dod_diff;
    const double oop_diff_ns = fastest_nanoseconds([&] { oop_diff = oop::diff(before, after); });
    const double dod_diff_ns = fastest_nanoseconds([&] { dod_diff = dod::diff(before_columns, after_columns); });
    const bool diffs_agree = oop_diff.changes.size() == dod_diff.size() &&
                             oop_diff.market_total == dod_diff.market_total &&
                             oop_diff.activity_total == dod_diff.activity_total &&
                             oop_diff.unattributed_total == dod_diff.unattributed_total;
    report("diff two snapshots", oop_diff_ns, dod_diff_ns, holdings, diffs_agree);
    return 0;
}
