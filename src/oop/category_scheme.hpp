/*
 * The list of allocation categories, in display order. Each category may
 * belong to a group (Domestic Equity) and an asset class (Equities); either
 * may be empty for categories that stand alone.
 */
#pragma once

#include <expected>
#include <string>
#include <string_view>
#include <vector>

namespace portfolio::oop {

struct Category {
    std::string name;
    std::string group;
    std::string asset_class;
};

class CategoryScheme {
public:
    std::expected<void, std::string> add(Category category);
    const Category* find(std::string_view name) const;

    const std::vector<Category>& categories() const { return categories_; }

private:
    std::vector<Category> categories_;
};

}
