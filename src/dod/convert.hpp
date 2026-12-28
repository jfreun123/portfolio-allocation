/*
 * Turns a Portfolio into the data-oriented snapshot that holds the same thing.
 */
#pragma once

#include "dod/snapshot.hpp"
#include "dod/universe.hpp"
#include "oop/portfolio.hpp"

namespace portfolio::dod {

Snapshot from_oop(const oop::Portfolio& portfolio, Universe& universe);

}
