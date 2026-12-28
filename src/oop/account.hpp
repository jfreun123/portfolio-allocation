/*
 * One account at a broker and the holdings in it. It owns its holdings.
 */
#pragma once

#include "core/money.hpp"
#include "core/tax_type.hpp"
#include "oop/holding.hpp"

#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace portfolio::oop {

using portfolio::parse_tax_type;
using portfolio::TaxType;
using portfolio::to_string;

class Account {
public:
    Account(std::string name, std::string broker, TaxType tax_type);

    void add(std::unique_ptr<Holding> holding);
    const Holding* find(std::string_view symbol) const;
    Money value() const;

    const std::string& name() const { return name_; }
    const std::string& broker() const { return broker_; }
    TaxType tax_type() const { return tax_type_; }
    const std::vector<std::unique_ptr<Holding>>& holdings() const { return holdings_; }

private:
    std::string name_;
    std::string broker_;
    TaxType tax_type_;
    std::vector<std::unique_ptr<Holding>> holdings_;
};

}
