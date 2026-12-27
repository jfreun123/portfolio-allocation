/*
 * A plan as the JSON document pf_life returns.
 *
 * Years are arrays rather than objects, since there are thousands of them; the
 * order is in year_figures and has to match LifeYear in the app.
 */
#pragma once

#include "app/life/today.hpp"

#include <string>

namespace portfolio::capi {

std::string life_json(const app::Life& life, const app::Today& today);

}
