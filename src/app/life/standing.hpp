/*
 * Which ticks matter next to each other.
 *
 * A tick is moot when every year comes out the same with it and without it, such
 * as a raise in a job that never comes. Nothing here knows what a tick does: it
 * is found by working the plan out both ways, so a new bet needs no rules of its
 * own. blocked_by is the ticked item that makes it moot, and empty when it changes
 * nothing by itself. It is always one that counts. Of two that cancel each other, the first is the moot one.
 *
 * opposite is the item it takes the place of, as inflation cannot be both higher
 * and lower.
 */
#pragma once

#include "app/life/outcome.hpp"

#include <functional>
#include <string_view>

namespace portfolio::app {

using Ticks = std::vector<bool>;

std::string_view opposite_of(std::string_view item);

std::vector<Standing> find_standings(const std::vector<std::string>& items, Ticks ticks, const std::function<Trace(const Ticks&)>& trace_of);

}
