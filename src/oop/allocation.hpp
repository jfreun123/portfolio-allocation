/*
 * Rollups of a portfolio's value along one dimension. Category-based slices
 * come back in scheme order and include categories that currently hold zero.
 */
#pragma once

#include "core/money.hpp"
#include "oop/category_scheme.hpp"
#include "oop/portfolio.hpp"

#include <string>
#include <vector>

namespace portfolio::oop {

struct Slice {
    std::string label;
    Money value;
};

std::vector<Slice> by_category(const Portfolio& portfolio, const CategoryScheme& scheme);
std::vector<Slice> by_group(const Portfolio& portfolio, const CategoryScheme& scheme);
std::vector<Slice> by_asset_class(const Portfolio& portfolio, const CategoryScheme& scheme);
std::vector<Slice> by_account(const Portfolio& portfolio);
std::vector<Slice> by_tax_type(const Portfolio& portfolio);

}
