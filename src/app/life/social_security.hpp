/*
 * Fills in what Social Security pays each person, from the pay they have on a
 * path between now and the age it is claimed. benefits.hpp has the formula. An
 * amount that was typed stays as it is.
 */
#pragma once

#include "app/life/path.hpp"

namespace portfolio::app {

bool is_social_security(const Decision& decision);
void fill_benefits(Decision& decision, const Path& path);

}
