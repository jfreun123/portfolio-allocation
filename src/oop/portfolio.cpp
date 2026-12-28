#include "oop/portfolio.hpp"

#include <utility>

namespace portfolio::oop {

Portfolio::Portfolio(Date as_of) : as_of_{as_of} {}

void Portfolio::add_account(Account account) {
    accounts_.push_back(std::move(account));
}

Account* Portfolio::find_account(std::string_view name) {
    for (Account& account : accounts_) {
        if (account.name() == name) {
            return &account;
        }
    }
    return nullptr;
}

const Account* Portfolio::find_account(std::string_view name) const {
    for (const Account& account : accounts_) {
        if (account.name() == name) {
            return &account;
        }
    }
    return nullptr;
}

Money Portfolio::value() const {
    Money total;
    for (const Account& account : accounts_) {
        total += account.value();
    }
    return total;
}

const Holding* find_holding(const Portfolio& portfolio, std::string_view symbol) {
    for (const Account& account : portfolio.accounts()) {
        const Holding* holding = account.find(symbol);
        if (holding != nullptr) {
            return holding;
        }
    }
    return nullptr;
}

}
