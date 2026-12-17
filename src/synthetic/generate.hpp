/*
 * Deterministic made-up portfolios, large enough for layout to matter.
 *
 * The same spec and step always produce the same portfolio. Step 0 is a
 * starting point; a later step reprices every symbol, changes the share
 * count of roughly one holding in ten, drops roughly one in fifty, moves
 * the value-only holdings (one in twenty) and opens a few new positions, so
 * consecutive steps exercise every kind of change.
 */
#pragma once

#include "core/date.hpp"
#include "oop/category_scheme.hpp"
#include "oop/portfolio.hpp"

#include <cstddef>
#include <cstdint>

namespace portfolio::synthetic {

struct Spec {
    std::size_t accounts = 200;
    std::size_t holdings_per_account = 500;
    std::size_t symbols = 5000;
    std::size_t categories = 12;
    std::uint64_t seed = 1;
};

oop::CategoryScheme make_scheme(const Spec& spec);
oop::Portfolio make_portfolio(const Spec& spec, const oop::CategoryScheme& scheme, Date as_of, std::uint64_t step);

}
