/*
 * Splits a path into stretches of years with the same budget. Two years belong
 * together when they list the same lines and none moves by more than a few
 * percent.
 */
#pragma once

#include "app/life/life.hpp"

namespace portfolio::app {

bool is_same_stage(const LifeYear& before, const LifeYear& after);
std::vector<Stage> split_stages(const std::vector<LifeYear>& years);

}
