/*
 * What Social Security would pay, by the 2026 formula.
 *
 * The best 35 years of pay are averaged, each up to the yearly limit, and
 * years without pay count as zero. The formula replaces most of a low average
 * and little of a high one. Pay is in today's money, which assumes the limit
 * and the formula rise about as fast as prices; by law they follow wages.
 *
 * claim_factor is what claiming early loses, from 62, or waiting gains, up to
 * 70, for anyone born in 1960 or later.
 */
#pragma once

#include "core/money.hpp"

#include <vector>

namespace portfolio::app {

inline constexpr double social_security_limit = 184'500;

Money yearly_benefit(std::vector<Money> yearly_pay);
double claim_factor(int age);

}
