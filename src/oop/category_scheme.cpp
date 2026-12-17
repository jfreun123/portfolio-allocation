#include "oop/category_scheme.hpp"

#include <format>
#include <utility>

namespace portfolio::oop {

std::expected<void, std::string> CategoryScheme::add(Category category) {
    if (category.name.empty()) {
        return std::unexpected("category name is empty");
    }
    if (find(category.name) != nullptr) {
        return std::unexpected(std::format("duplicate category '{}'", category.name));
    }
    categories_.push_back(std::move(category));
    return {};
}

const Category* CategoryScheme::find(std::string_view name) const {
    for (const Category& category : categories_) {
        if (category.name == name) {
            return &category;
        }
    }
    return nullptr;
}

}
