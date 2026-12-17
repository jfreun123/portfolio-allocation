/*
 * Object-oriented baseline engine. A Holding is anything with a dollar value
 * inside an account: a SharePosition is shares times price, a ValueHolding is
 * a bare dollar amount (cash, or a plan fund reported by value only).
 */
#pragma once

#include "core/money.hpp"

#include <memory>
#include <optional>
#include <string>

namespace portfolio::oop {

class Holding {
public:
    Holding(std::string symbol, std::string name, std::string category, std::string note);
    virtual ~Holding() = default;

    virtual Money value() const = 0;
    virtual std::unique_ptr<Holding> clone() const = 0;
    virtual std::optional<Quantity> shares() const;
    virtual std::optional<Price> price() const;

    void set_cost_basis(std::optional<Money> cost_basis) { cost_basis_ = cost_basis; }
    std::optional<Money> cost_basis() const { return cost_basis_; }

    const std::string& symbol() const { return symbol_; }
    const std::string& name() const { return name_; }
    const std::string& category() const { return category_; }
    const std::string& note() const { return note_; }

private:
    std::string symbol_;
    std::string name_;
    std::string category_;
    std::string note_;
    std::optional<Money> cost_basis_;
};

class SharePosition final : public Holding {
public:
    SharePosition(std::string symbol, std::string name, std::string category, std::string note, Quantity shares,
                  Price price);

    Money value() const override;
    std::unique_ptr<Holding> clone() const override;
    std::optional<Quantity> shares() const override;
    std::optional<Price> price() const override;

private:
    Quantity shares_;
    Price price_;
};

class ValueHolding final : public Holding {
public:
    ValueHolding(std::string symbol, std::string name, std::string category, std::string note, Money value);

    Money value() const override;
    std::unique_ptr<Holding> clone() const override;

private:
    Money value_;
};

}
