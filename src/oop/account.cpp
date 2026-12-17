#include "oop/account.hpp"

#include <utility>

namespace portfolio::oop {

Account::Account(std::string name, std::string broker, TaxType tax_type)
    : name_{std::move(name)}, broker_{std::move(broker)}, tax_type_{tax_type} {}

void Account::add(std::unique_ptr<Holding> holding) {
    holdings_.push_back(std::move(holding));
}

const Holding* Account::find(std::string_view symbol) const {
    for (const std::unique_ptr<Holding>& holding : holdings_) {
        if (holding->symbol() == symbol) {
            return holding.get();
        }
    }
    return nullptr;
}

Money Account::value() const {
    Money total;
    for (const std::unique_ptr<Holding>& holding : holdings_) {
        total += holding->value();
    }
    return total;
}

}
