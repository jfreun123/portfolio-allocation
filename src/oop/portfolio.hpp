/*
 * Every account on one day.
 */
#pragma once

#include "core/date.hpp"
#include "core/money.hpp"
#include "oop/account.hpp"

#include <string_view>
#include <vector>

namespace portfolio::oop {

class Portfolio {
public:
    explicit Portfolio(Date as_of);

    void add_account(Account account);
    Account* find_account(std::string_view name);
    const Account* find_account(std::string_view name) const;
    Money value() const;

    Date as_of() const { return as_of_; }
    const std::vector<Account>& accounts() const { return accounts_; }

private:
    Date as_of_;
    std::vector<Account> accounts_;
};

const Holding* find_holding(const Portfolio& portfolio, std::string_view symbol);

}
