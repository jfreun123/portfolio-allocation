#include "oop/holding.hpp"

#include <utility>

namespace portfolio::oop {

Holding::Holding(std::string symbol, std::string name, std::string category, std::string note)
    : symbol_{std::move(symbol)},
      name_{std::move(name)},
      category_{std::move(category)},
      note_{std::move(note)} {}

std::optional<Quantity> Holding::shares() const {
    return std::nullopt;
}

std::optional<Price> Holding::price() const {
    return std::nullopt;
}

SharePosition::SharePosition(std::string symbol, std::string name, std::string category, std::string note,
                             Quantity shares, Price price)
    : Holding{std::move(symbol), std::move(name), std::move(category), std::move(note)},
      shares_{shares},
      price_{price} {}

Money SharePosition::value() const {
    return market_value(shares_, price_);
}

std::unique_ptr<Holding> SharePosition::clone() const {
    return std::make_unique<SharePosition>(*this);
}

std::optional<Quantity> SharePosition::shares() const {
    return shares_;
}

std::optional<Price> SharePosition::price() const {
    return price_;
}

ValueHolding::ValueHolding(std::string symbol, std::string name, std::string category, std::string note, Money value)
    : Holding{std::move(symbol), std::move(name), std::move(category), std::move(note)}, value_{value} {}

Money ValueHolding::value() const {
    return value_;
}

std::unique_ptr<Holding> ValueHolding::clone() const {
    return std::make_unique<ValueHolding>(*this);
}

}
