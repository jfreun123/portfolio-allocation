#include "oop/allocation.hpp"

#include <memory>

namespace portfolio::oop {

namespace {

void add_to(std::vector<Slice>& slices, const std::string& label, Money value) {
    if (label.empty()) {
        return;
    }
    for (Slice& slice : slices) {
        if (slice.label == label) {
            slice.value += value;
            return;
        }
    }
    slices.push_back(Slice{label, value});
}

std::vector<Slice> by_scheme_field(const Portfolio& portfolio, const CategoryScheme& scheme,
                                   std::string Category::* field) {
    std::vector<Slice> slices;
    for (const Category& category : scheme.categories()) {
        add_to(slices, category.*field, Money{});
    }
    for (const Account& account : portfolio.accounts()) {
        for (const std::unique_ptr<Holding>& holding : account.holdings()) {
            const Category* category = scheme.find(holding->category());
            if (category != nullptr) {
                add_to(slices, category->*field, holding->value());
            }
        }
    }
    return slices;
}

}

std::vector<Slice> by_category(const Portfolio& portfolio, const CategoryScheme& scheme) {
    return by_scheme_field(portfolio, scheme, &Category::name);
}

std::vector<Slice> by_group(const Portfolio& portfolio, const CategoryScheme& scheme) {
    return by_scheme_field(portfolio, scheme, &Category::group);
}

std::vector<Slice> by_asset_class(const Portfolio& portfolio, const CategoryScheme& scheme) {
    return by_scheme_field(portfolio, scheme, &Category::asset_class);
}

std::vector<Slice> by_account(const Portfolio& portfolio) {
    std::vector<Slice> slices;
    for (const Account& account : portfolio.accounts()) {
        slices.push_back(Slice{account.name(), account.value()});
    }
    return slices;
}

std::vector<Slice> by_tax_type(const Portfolio& portfolio) {
    std::vector<Slice> slices;
    for (const Account& account : portfolio.accounts()) {
        add_to(slices, std::string{to_string(account.tax_type())}, account.value());
    }
    return slices;
}

}
