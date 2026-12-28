/*
 * What happened over time, as JSON for the front end.
 */
#pragma once

#include "app/contributions.hpp"
#include "app/estimate.hpp"
#include "app/gains.hpp"
#include "app/history.hpp"
#include "app/performance.hpp"
#include "app/swings.hpp"
#include "app/years.hpp"

#include <string>

namespace portfolio::capi {

std::string contributions_json(const app::Contributions& contributions);
std::string swings_json(const app::SwingReport& report);
std::string gains_json(const app::GainReport& report);
std::string estimates_json(const app::EstimateResult& result);
std::string merged_json(const app::MergeResult& merged);
std::string years_json(const app::YearReview& review);
std::string performance_json(const app::Performance& found);

}
