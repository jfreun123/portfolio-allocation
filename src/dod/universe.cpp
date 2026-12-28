#include "dod/universe.hpp"

namespace portfolio::dod {

namespace {

std::uint16_t intern(std::vector<std::string>& names, const std::string& name) {
    if (name.empty()) {
        return Universe::none;
    }
    for (std::size_t i = 0; i < names.size(); ++i) {
        if (names[i] == name) {
            return static_cast<std::uint16_t>(i);
        }
    }
    names.push_back(name);
    return static_cast<std::uint16_t>(names.size() - 1);
}

}

std::uint16_t Universe::account_id(const std::string& name, TaxType tax_type) {
    const auto found = account_index_.find(name);
    if (found != account_index_.end()) {
        return found->second;
    }
    const auto id = static_cast<std::uint16_t>(account_names.size());
    account_names.push_back(name);
    account_tax_type.push_back(tax_type);
    account_index_.emplace(name, id);
    return id;
}

std::uint32_t Universe::symbol_id(const std::string& symbol) {
    const auto found = symbol_index_.find(symbol);
    if (found != symbol_index_.end()) {
        return found->second;
    }
    const auto id = static_cast<std::uint32_t>(symbols.size());
    symbols.push_back(symbol);
    symbol_index_.emplace(symbol, id);
    return id;
}

std::uint16_t Universe::category_id(const std::string& name) const {
    const auto found = category_index_.find(name);
    return found != category_index_.end() ? found->second : none;
}

Universe make_universe(const oop::CategoryScheme& scheme) {
    Universe universe;
    for (const oop::Category& category : scheme.categories()) {
        const auto id = static_cast<std::uint16_t>(universe.category_names.size());
        universe.category_names.push_back(category.name);
        universe.category_group.push_back(intern(universe.group_names, category.group));
        universe.category_class.push_back(intern(universe.class_names, category.asset_class));
        universe.category_index_.emplace(category.name, id);
    }
    return universe;
}

}
