#include "oop/diff.hpp"

#include <cstdint>
#include <format>
#include <memory>

namespace portfolio::oop {

namespace {

Change describe(const std::string& account, const Holding* before, const Holding* after) {
    const Holding* present = after != nullptr ? after : before;

    Change change;
    change.account = account;
    change.symbol = present->symbol();
    if (before != nullptr) {
        if (before->symbol() != change.symbol) {
            change.old_symbol = before->symbol();
        }
        change.old_value = before->value();
        change.old_shares = before->shares();
        change.old_price = before->price();
    }
    if (after != nullptr) {
        change.new_value = after->value();
        change.new_shares = after->shares();
        change.new_price = after->price();
    }
    const Money delta = change.new_value - change.old_value;

    if (before == nullptr) {
        change.kind = ChangeKind::Added;
        change.activity_effect = delta;
    } else if (after == nullptr) {
        change.kind = ChangeKind::Removed;
        change.activity_effect = delta;
    } else if (change.old_shares && change.new_shares && change.new_price) {
        const Money repriced = market_value(*change.old_shares, *change.new_price);
        change.market_effect = repriced - change.old_value;
        change.activity_effect = change.new_value - repriced;
        change.kind = *change.old_shares == *change.new_shares ? ChangeKind::PriceChanged : ChangeKind::SharesChanged;
    } else {
        change.kind = ChangeKind::ValueChanged;
        change.unattributed_effect = delta;
    }
    return change;
}

bool is_unchanged(const Change& change) {
    return change.old_symbol.empty() && change.old_value == change.new_value &&
           change.old_shares == change.new_shares && change.old_price == change.new_price &&
           change.kind != ChangeKind::Added && change.kind != ChangeKind::Removed;
}

const Holding* find_before(const Account* old_account, const std::string& symbol,
                           const std::vector<Rename>& renames) {
    if (old_account == nullptr) {
        return nullptr;
    }
    const Holding* holding = old_account->find(symbol);
    if (holding != nullptr) {
        return holding;
    }
    for (const Rename& rename : renames) {
        if (rename.to == symbol) {
            holding = old_account->find(rename.from);
            if (holding != nullptr) {
                return holding;
            }
        }
    }
    return nullptr;
}

bool is_still_held(const Account* account, const std::string& old_symbol, const std::vector<Rename>& renames) {
    if (account == nullptr) {
        return false;
    }
    if (account->find(old_symbol) != nullptr) {
        return true;
    }
    for (const Rename& rename : renames) {
        if (rename.from == old_symbol && account->find(rename.to) != nullptr) {
            return true;
        }
    }
    return false;
}

void record(PortfolioDiff& result, const Change& change) {
    if (is_unchanged(change)) {
        return;
    }
    result.market_total += change.market_effect;
    result.activity_total += change.activity_effect;
    result.unattributed_total += change.unattributed_effect;
    result.changes.push_back(change);
}

}

std::string_view to_string(ChangeKind kind) {
    switch (kind) {
    case ChangeKind::Added:
        return "added";
    case ChangeKind::Removed:
        return "removed";
    case ChangeKind::SharesChanged:
        return "shares changed";
    case ChangeKind::PriceChanged:
        return "price changed";
    case ChangeKind::ValueChanged:
        return "value changed";
    }
    return "value changed";
}

std::string_view to_string(Event event) {
    switch (event) {
    case Event::Bought:
        return "bought";
    case Event::Sold:
        return "sold";
    case Event::ReinvestedDividend:
        return "reinvested dividend";
    case Event::PriceChange:
        return "price change";
    case Event::CashMoved:
        return "cash";
    case Event::Other:
        return "other";
    }
    return "other";
}

std::expected<Event, std::string> parse_event(std::string_view text) {
    const Event events[] = {Event::Bought,      Event::Sold,      Event::ReinvestedDividend,
                            Event::PriceChange, Event::CashMoved, Event::Other};
    for (Event event : events) {
        if (to_string(event) == text) {
            return event;
        }
    }
    return std::unexpected(std::format("'{}' is not an event", text));
}

Event classify(const Change& change) {
    switch (change.kind) {
    case ChangeKind::Added:
        return Event::Bought;
    case ChangeKind::Removed:
        return Event::Sold;
    case ChangeKind::PriceChanged:
        return Event::PriceChange;
    case ChangeKind::SharesChanged: {
        const std::int64_t before = change.old_shares->ten_thousandths;
        const std::int64_t after = change.new_shares->ten_thousandths;
        if (after < before) {
            return Event::Sold;
        }
        const bool is_small = (after - before) * 100 <= before * reinvestment_limit_percent;
        return is_small ? Event::ReinvestedDividend : Event::Bought;
    }
    case ChangeKind::ValueChanged:
        return change.symbol == "CASH" ? Event::CashMoved : Event::Other;
    }
    return Event::Other;
}

PortfolioDiff diff(const Portfolio& before, const Portfolio& after, const std::vector<Rename>& renames) {
    PortfolioDiff result;
    result.from = before.as_of();
    result.to = after.as_of();
    result.old_total = before.value();
    result.new_total = after.value();

    for (const Account& account : after.accounts()) {
        const Account* old_account = before.find_account(account.name());
        for (const std::unique_ptr<Holding>& holding : account.holdings()) {
            const Holding* old_holding = find_before(old_account, holding->symbol(), renames);
            record(result, describe(account.name(), old_holding, holding.get()));
        }
    }

    for (const Account& old_account : before.accounts()) {
        const Account* account = after.find_account(old_account.name());
        for (const std::unique_ptr<Holding>& old_holding : old_account.holdings()) {
            if (!is_still_held(account, old_holding->symbol(), renames)) {
                record(result, describe(old_account.name(), old_holding.get(), nullptr));
            }
        }
    }
    return result;
}

}
