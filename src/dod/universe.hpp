/*
 * Data-oriented engine, part one: names become numbers.
 *
 * A Universe interns every account, symbol and category name once and hands
 * back a small integer id. Snapshots then store only ids, so the hot loops
 * never touch a string. Categories carry the id of their group and asset
 * class, or `none` when they stand alone. One Universe is shared by every
 * snapshot that will be compared, so equal ids mean equal names.
 */
#pragma once

#include "core/tax_type.hpp"
#include "oop/category_scheme.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace portfolio::dod {

struct Universe {
    static constexpr std::uint16_t none = 0xFFFF;

    std::vector<std::string> account_names;
    std::vector<TaxType> account_tax_type;
    std::vector<std::string> symbols;
    std::vector<std::string> category_names;
    std::vector<std::uint16_t> category_group;
    std::vector<std::uint16_t> category_class;
    std::vector<std::string> group_names;
    std::vector<std::string> class_names;

    std::uint16_t account_id(const std::string& name, TaxType tax_type);
    std::uint32_t symbol_id(const std::string& symbol);
    std::uint16_t category_id(const std::string& name) const;

private:
    friend Universe make_universe(const oop::CategoryScheme& scheme);

    std::unordered_map<std::string, std::uint16_t> account_index_;
    std::unordered_map<std::string, std::uint32_t> symbol_index_;
    std::unordered_map<std::string, std::uint16_t> category_index_;
};

Universe make_universe(const oop::CategoryScheme& scheme);

}
