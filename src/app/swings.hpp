/*
 * swings splits how much the whole portfolio's weekly return varied between
 * the holdings and labels that made it vary. Each Friday-to-Friday return is
 * the sum of what every holding earned that week divided by all the money
 * that was in, so a holding's share is the covariance of its piece with the
 * whole, divided by the variance of the whole. The shares add up to 100%; a
 * negative one steadied the portfolio. money_bp is the average part of the
 * money that was in it. A symbol held in several accounts is one row. The
 * report is empty for fewer than fewest_risk_weeks (benchmark.hpp) weeks.
 */
#pragma once

#include "core/date.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <string>
#include <vector>

namespace portfolio::app {

struct SwingShare {
    std::string category;
    std::string label;
    std::int64_t money_bp = 0;
    std::int64_t swing_bp = 0;
};

struct SwingReport {
    std::size_t weeks = 0;
    std::vector<SwingShare> labels;
    std::vector<SwingShare> holdings;
};

std::expected<SwingReport, std::string> swings(const std::filesystem::path& data_dir, Date from);

}
