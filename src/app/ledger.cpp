#include "app/ledger.hpp"

#include "core/lists.hpp"
#include "oop/loader.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <set>

namespace portfolio::app {

namespace {

constexpr int stale_price_days = 10;
constexpr int implied_price_days = 45;
constexpr int alias_reference_days = 7;
constexpr double alias_price_tolerance = 0.015;
constexpr int successor_depth = 5;
constexpr std::int64_t smallest_priced_units = 2'000;

std::optional<Price> implied_price(const Transaction& transaction) {
    if (magnitude(transaction.units) < smallest_priced_units || transaction.amount == Money{}) {
        return std::nullopt;
    }
    const double units = magnitude(transaction.units) / 10'000.0;
    const double dollars = magnitude(transaction.amount.cents) / 100.0;
    return Price{static_cast<std::int64_t>(dollars / units * 10'000.0 + 0.5)};
}

std::expected<PriceTable, std::string> read_prices(const std::filesystem::path& data_dir) {
    PriceTable prices;
    const std::filesystem::path path = data_dir / "history" / "prices.csv";
    if (!std::filesystem::exists(path)) {
        return prices;
    }
    const auto table = read_csv(path);
    if (!table) {
        return std::unexpected(table.error());
    }
    const auto columns = table->columns({"symbol", "date", "price"});
    if (!columns) {
        return std::unexpected("prices: " + columns.error());
    }
    const std::vector<std::size_t>& c = *columns;
    for (std::size_t row = 0; row < table->rows.size(); ++row) {
        const std::vector<std::string>& cells = table->rows[row];
        const auto date = parse_date(cells[c[1]]);
        const auto price = parse_price(cells[c[2]]);
        if (!date || !price) {
            return std::unexpected(std::format("prices line {} cannot be read", row + 2));
        }
        prices[cells[c[0]]].push_back(PricePoint{*date, *price});
    }
    for (auto& [symbol, points] : prices) {
        std::sort(points.begin(), points.end(),
                  [](const PricePoint& a, const PricePoint& b) { return a.date < b.date; });
    }
    return prices;
}

std::optional<Price> held_price(const Ledger& ledger, std::size_t index, const std::string& symbol) {
    const oop::Holding* holding = oop::find_holding(ledger.real[index], symbol);
    for (const oop::SecurityInfo& security : ledger.securities) {
        if (holding == nullptr && security.symbol == symbol && !security.formerly.empty()) {
            holding = oop::find_holding(ledger.real[index], security.formerly);
        }
    }
    return holding != nullptr ? holding->price() : std::nullopt;
}

std::optional<Price> latest_published(const PriceTable& table, const std::string& symbol, Date target,
                                      int allowed_days) {
    const auto found = table.find(symbol);
    if (found == table.end()) {
        return std::nullopt;
    }
    std::optional<PricePoint> latest;
    for (const PricePoint& point : found->second) {
        if (!(target < point.date)) {
            latest = point;
        }
    }
    if (latest && (std::chrono::sys_days(target) - std::chrono::sys_days(latest->date)).count() <= allowed_days) {
        return latest->price;
    }
    return std::nullopt;
}

std::optional<Price> reference_price(const Ledger& ledger, const std::string& symbol, Date date) {
    const std::optional<Price> published = latest_published(ledger.published, symbol, date, alias_reference_days);
    if (published) {
        return published;
    }
    for (std::size_t i = 0; i < ledger.real_dates.size(); ++i) {
        const std::int64_t gap = magnitude((std::chrono::sys_days(ledger.real_dates[i]) - std::chrono::sys_days(date)).count());
        if (gap <= alias_reference_days) {
            const std::optional<Price> price = held_price(ledger, i, symbol);
            if (price) {
                return price;
            }
        }
    }
    return std::nullopt;
}

bool matches_by_price(const Ledger& ledger, const std::string& account, const std::string& code,
                      const std::string& candidate) {
    std::size_t compared = 0;
    std::int64_t rebuilt = 0;
    const oop::Account* holder = ledger.real.back().find_account(account);
    const oop::Holding* holding = holder != nullptr ? holder->find(candidate) : nullptr;
    if (holding == nullptr || !holding->shares()) {
        return false;
    }
    rebuilt = holding->shares()->ten_thousandths;
    for (const Transaction& transaction : ledger.transactions) {
        if (transaction.account != account || transaction.symbol != code) {
            continue;
        }
        if (!(ledger.real_dates.back() < transaction.date)) {
            rebuilt -= transaction.units;
            if (rebuilt < -share_tolerance) {
                return false;
            }
        }
        const std::optional<Price> traded = implied_price(transaction);
        const std::optional<Price> reference = reference_price(ledger, candidate, transaction.date);
        if (!traded || !reference) {
            continue;
        }
        const double gap = magnitude(traded->ten_thousandths - reference->ten_thousandths);
        if (gap > reference->ten_thousandths * alias_price_tolerance) {
            return false;
        }
        ++compared;
    }
    return compared > 0;
}

void resolve_codes(Ledger& ledger) {
    std::map<Key, std::set<std::string>> own;
    for (const Transaction& transaction : ledger.transactions) {
        if (!transaction.symbol.empty() && transaction.units != 0) {
            own[{transaction.account, transaction.symbol}];
        }
    }

    std::map<Key, std::vector<std::string>> claims;
    for (const auto& [key, unused] : own) {
        const std::string& account = key.first;
        const std::string& code = key.second;
        bool is_known = false;
        for (const oop::Portfolio& portfolio : ledger.real) {
            is_known = is_known || oop::find_holding(portfolio, code) != nullptr;
        }
        const oop::Account* holder = ledger.real.back().find_account(account);
        if (is_known || holder == nullptr) {
            continue;
        }
        for (const std::unique_ptr<oop::Holding>& holding : holder->holdings()) {
            const std::string candidate = current_symbol(ledger.securities, holding->symbol());
            if (own.find({account, candidate}) == own.end() &&
                matches_by_price(ledger, account, code, holding->symbol())) {
                claims[{account, candidate}].push_back(code);
            }
        }
    }

    for (const auto& [key, codes] : claims) {
        if (codes.size() != 1) {
            ledger.notes.push_back(std::format(
                "{} in {} could be more than one of the codes in its transactions, so none was matched to it",
                key.second, key.first));
            continue;
        }
        std::size_t claimed_by = 0;
        for (const auto& [other, other_codes] : claims) {
            if (other.first == key.first && contains(other_codes, codes[0])) {
                ++claimed_by;
            }
        }
        if (claimed_by == 1) {
            ledger.learned_codes[codes[0]] = key.second;
        }
    }
    for (const auto& [code, symbol] : ledger.learned_codes) {
        for (Transaction& transaction : ledger.transactions) {
            if (transaction.symbol == code) {
                transaction.symbol = symbol;
            }
        }
        ledger.notes.push_back(std::format(
            "{} in the transactions is {}: every price it traded at agrees and its units add up to the holding",
            code, symbol));
    }
}

void drop_cash_equivalents(Ledger& ledger) {
    std::map<std::string, bool> trades_at_one;
    for (const Transaction& transaction : ledger.transactions) {
        if (transaction.symbol.empty() || transaction.units == 0) {
            continue;
        }
        const bool at_one = magnitude(transaction.units) == magnitude(transaction.amount.cents) * 100;
        const auto found = trades_at_one.find(transaction.symbol);
        if (found == trades_at_one.end()) {
            trades_at_one[transaction.symbol] = at_one;
        } else {
            found->second = found->second && at_one;
        }
    }
    for (const auto& [symbol, at_one] : trades_at_one) {
        bool is_held = false;
        for (const oop::Portfolio& portfolio : ledger.real) {
            is_held = is_held || oop::find_holding(portfolio, symbol) != nullptr;
        }
        if (!at_one || is_held) {
            continue;
        }
        for (Transaction& transaction : ledger.transactions) {
            if (transaction.symbol == symbol) {
                transaction.units = 0;
            }
        }
        ledger.notes.push_back(
            std::format("{} only ever trades at exactly $1.00 a unit, so it is treated as cash", symbol));
    }
}

void find_successors(Ledger& ledger) {
    for (const Transaction& out : ledger.transactions) {
        if (out.type != "EXCHANGEOUT" || out.symbol.empty()) {
            continue;
        }
        std::vector<std::string> matches;
        for (const Transaction& in : ledger.transactions) {
            if (in.type == "EXCHANGEIN" && in.account == out.account && in.date == out.date &&
                magnitude(in.amount.cents) == magnitude(out.amount.cents) && in.symbol != out.symbol) {
                add_once(matches, in.symbol);
            }
        }
        if (matches.size() != 1 || ledger.successors.find(out.symbol) != ledger.successors.end()) {
            continue;
        }
        ledger.successors[out.symbol] = matches[0];
        ledger.notes.push_back(std::format("{} was exchanged into {} on {}; it is shown under that holding's label",
                                             out.symbol, matches[0], format_date(out.date)));
    }
}

}

std::optional<Price> nearest(const PriceTable& table, const std::string& symbol, Date target, int allowed_days) {
    const auto found = table.find(symbol);
    if (found == table.end()) {
        return std::nullopt;
    }
    std::optional<PricePoint> best;
    std::int64_t best_gap = 0;
    for (const PricePoint& point : found->second) {
        std::int64_t gap = (std::chrono::sys_days(target) - std::chrono::sys_days(point.date)).count();
        if (gap < 0) {
            gap = -gap * 2;
        }
        if (!best || gap < best_gap) {
            best = point;
            best_gap = gap;
        }
    }
    if (best && best_gap <= allowed_days) {
        return best->price;
    }
    return std::nullopt;
}

std::optional<Price> price_at(const Ledger& ledger, const std::string& symbol, Date target) {
    const std::optional<Price> published = latest_published(ledger.published, symbol, target, stale_price_days);
    if (published) {
        return published;
    }
    const std::optional<Price> traded = nearest(ledger.implied, symbol, target, implied_price_days);
    if (traded) {
        return traded;
    }
    std::optional<std::pair<Date, Price>> before;
    std::optional<std::pair<Date, Price>> after;
    for (std::size_t i = 0; i < ledger.real_dates.size(); ++i) {
        const std::optional<Price> price = held_price(ledger, i, symbol);
        if (!price) {
            continue;
        }
        if (!(target < ledger.real_dates[i])) {
            before = std::pair{ledger.real_dates[i], *price};
        } else if (!after) {
            after = std::pair{ledger.real_dates[i], *price};
        }
    }
    if (before && after) {
        const double span = (std::chrono::sys_days(after->first) - std::chrono::sys_days(before->first)).count();
        const double along = (std::chrono::sys_days(target) - std::chrono::sys_days(before->first)).count();
        const double start = before->second.ten_thousandths;
        const double end = after->second.ten_thousandths;
        return Price{static_cast<std::int64_t>(start + (end - start) * along / span + 0.5)};
    }
    if (before) {
        return before->second;
    }
    if (after) {
        return after->second;
    }
    return std::nullopt;
}

std::string category_of(const Ledger& ledger, std::string symbol) {
    for (int depth = 0; depth < successor_depth; ++depth) {
        for (const oop::SecurityInfo& security : ledger.securities) {
            if (security.symbol == symbol && ledger.scheme.find(security.category) != nullptr &&
                security.category != "Uncategorized") {
                return security.category;
            }
        }
        for (std::size_t i = ledger.real.size(); i-- > 0;) {
            const oop::Holding* holding = oop::find_holding(ledger.real[i], symbol);
            if (holding != nullptr) {
                return holding->category();
            }
        }
        const auto next = ledger.successors.find(symbol);
        if (next == ledger.successors.end()) {
            break;
        }
        symbol = next->second;
    }
    return "Uncategorized";
}

std::string name_of(const Ledger& ledger, const std::string& symbol, const std::string& fallback) {
    for (std::size_t i = ledger.real.size(); i-- > 0;) {
        const oop::Holding* holding = oop::find_holding(ledger.real[i], symbol);
        if (holding != nullptr && !holding->name().empty()) {
            return holding->name();
        }
    }
    return fallback.empty() ? symbol : fallback;
}

std::string current_symbol(const std::vector<oop::SecurityInfo>& securities, const std::string& symbol) {
    const oop::SecurityInfo* known = oop::find_security(securities, symbol);
    const std::string resolved = known != nullptr ? known->symbol : symbol;
    for (const oop::SecurityInfo& security : securities) {
        if (security.formerly == resolved) {
            return security.symbol;
        }
    }
    return resolved;
}

std::expected<Ledger, std::string> read_ledger(const std::filesystem::path& data_dir) {
    Ledger ledger;
    ledger.data_dir = data_dir;
    auto scheme = oop::read_categories(data_dir);
    if (!scheme) {
        return std::unexpected(scheme.error());
    }
    const auto real_dates = oop::list_snapshots(data_dir);
    if (!real_dates) {
        return std::unexpected(real_dates.error());
    }
    if (real_dates->empty()) {
        return std::unexpected("there is no real snapshot to rebuild history from");
    }
    ledger.real_dates = *real_dates;
    auto securities = oop::read_securities(data_dir);
    if (!securities) {
        return std::unexpected(securities.error());
    }
    ledger.securities = std::move(*securities);
    auto accounts = read_csv(data_dir / "accounts.csv");
    if (!accounts) {
        return std::unexpected(accounts.error());
    }
    ledger.accounts = std::move(*accounts);
    auto transactions = read_transactions(data_dir);
    if (!transactions) {
        return std::unexpected(transactions.error());
    }
    for (Transaction& transaction : *transactions) {
        if (!transaction.symbol.empty()) {
            transaction.symbol = current_symbol(ledger.securities, transaction.symbol);
        }
    }
    ledger.transactions = std::move(*transactions);
    auto published = read_prices(data_dir);
    if (!published) {
        return std::unexpected(published.error());
    }
    ledger.published = std::move(*published);

    ledger.scheme = std::move(*scheme);
    for (Date date : ledger.real_dates) {
        auto portfolio = oop::read_snapshot(data_dir, ledger.scheme, date);
        if (!portfolio) {
            return std::unexpected(portfolio.error());
        }
        ledger.real.push_back(std::move(*portfolio));
    }

    resolve_codes(ledger);
    drop_cash_equivalents(ledger);
    find_successors(ledger);

    for (const Transaction& transaction : ledger.transactions) {
        add_once(ledger.covered_accounts, transaction.account);
        const std::optional<Price> price = transaction.symbol.empty() ? std::nullopt : implied_price(transaction);
        if (price) {
            ledger.implied[transaction.symbol].push_back(PricePoint{transaction.date, *price});
        }
    }
    for (const oop::Portfolio& portfolio : ledger.real) {
        for (const oop::Account& account : portfolio.accounts()) {
            if (account.find("CASH") != nullptr) {
                add_once(ledger.cash_accounts, account.name());
            }
        }
    }
    for (const oop::Account& account : ledger.real.back().accounts()) {
        if (!account.holdings().empty() && !contains(ledger.covered_accounts, account.name())) {
            ledger.notes.push_back(
                std::format("{} has no transaction history, so its share counts are held steady", account.name()));
        }
    }
    const auto estimated = oop::list_snapshots(data_dir, "estimates");
    const bool reaches_back = estimated && !estimated->empty() && estimated->front() < ledger.real_dates.front();
    ledger.covered_from = reaches_back ? Date{std::chrono::sys_days{estimated->front()} - std::chrono::days{6}} : ledger.real_dates.front();
    return ledger;
}

}
