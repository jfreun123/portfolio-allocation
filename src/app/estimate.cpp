#include "app/estimate.hpp"

#include "app/benchmark.hpp"

#include "core/csv.hpp"
#include "core/money.hpp"
#include "oop/allocation.hpp"
#include "oop/import.hpp"
#include "oop/loader.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <format>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <iterator>
#include <limits>
#include <set>
#include <string_view>
#include <system_error>
#include <utility>

namespace portfolio::app {

namespace {

constexpr std::int64_t share_tolerance = 5;
constexpr std::int64_t cash_tolerance_cents = 100;
constexpr int stale_price_days = 10;
constexpr int implied_price_days = 45;
constexpr int alias_reference_days = 7;
constexpr double alias_price_tolerance = 0.015;
constexpr int successor_depth = 5;
constexpr std::int64_t smallest_priced_units = 2'000;
constexpr double smallest_rate_base_cents = 10'000.0;

struct Transaction {
    Date date;
    std::string account;
    std::string symbol;
    std::string type;
    std::int64_t units = 0;
    Money amount;
};

struct PricePoint {
    Date date;
    Price price;
};

struct Position {
    std::string name;
    std::int64_t shares = 0;
};

using Key = std::pair<std::string, std::string>;
using PriceTable = std::map<std::string, std::vector<PricePoint>>;

struct State {
    std::map<Key, Position> shares;
    std::map<std::string, Money> cash;
    std::map<Key, Money> fixed;
};

struct Prepared {
    oop::CategoryScheme scheme;
    std::vector<Date> real_dates;
    std::vector<oop::Portfolio> real;
    std::vector<oop::SecurityInfo> securities;
    std::vector<Transaction> transactions;
    PriceTable published;
    PriceTable implied;
    std::map<std::string, std::string> successors;
    std::vector<std::string> cash_accounts;
    std::vector<std::string> covered_accounts;
    std::vector<std::string> notes;
};

std::chrono::sys_days days(Date date) {
    return std::chrono::sys_days{date};
}

std::int64_t magnitude(std::int64_t value) {
    return value < 0 ? -value : value;
}

void add_once(std::vector<std::string>& values, const std::string& value) {
    if (std::find(values.begin(), values.end(), value) == values.end()) {
        values.push_back(value);
    }
}

bool contains(const std::vector<std::string>& values, const std::string& value) {
    return std::find(values.begin(), values.end(), value) != values.end();
}

std::optional<Price> implied_price(const Transaction& transaction) {
    if (magnitude(transaction.units) < smallest_priced_units || transaction.amount == Money{}) {
        return std::nullopt;
    }
    const double units = magnitude(transaction.units) / 10'000.0;
    const double dollars = magnitude(transaction.amount.cents) / 100.0;
    return Price{static_cast<std::int64_t>(dollars / units * 10'000.0 + 0.5)};
}

std::expected<std::vector<Transaction>, std::string> read_transactions(const std::filesystem::path& data_dir) {
    const auto table = read_csv(data_dir / "history" / "transactions.csv");
    if (!table) {
        return std::unexpected(table.error());
    }
    const auto columns = table->columns({"date", "account", "symbol", "type", "units", "amount"});
    if (!columns) {
        return std::unexpected("transactions: " + columns.error());
    }
    const std::vector<std::size_t>& c = *columns;
    std::vector<Transaction> transactions;
    for (std::size_t row = 0; row < table->rows.size(); ++row) {
        const std::vector<std::string>& cells = table->rows[row];
        const auto date = parse_date(cells[c[0]]);
        if (!date) {
            return std::unexpected(std::format("transactions line {}: {}", row + 2, date.error()));
        }
        Transaction transaction{*date, cells[c[1]], cells[c[2]], cells[c[3]], 0, Money{}};
        if (!cells[c[4]].empty()) {
            const auto units = parse_quantity(cells[c[4]]);
            if (!units) {
                return std::unexpected(std::format("transactions line {}: units {}", row + 2, units.error()));
            }
            transaction.units = units->ten_thousandths;
            if (transaction.type == "SELL" && transaction.units > 0) {
                transaction.units = -transaction.units;
            }
            if (transaction.type == "BUY" && transaction.units < 0) {
                transaction.units = -transaction.units;
            }
        }
        if (!cells[c[5]].empty()) {
            const auto amount = parse_money(cells[c[5]]);
            if (!amount) {
                return std::unexpected(std::format("transactions line {}: amount {}", row + 2, amount.error()));
            }
            transaction.amount = *amount;
        }
        transactions.push_back(transaction);
    }
    return transactions;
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

const oop::Holding* held(const oop::Portfolio& portfolio, const std::string& symbol) {
    for (const oop::Account& account : portfolio.accounts()) {
        const oop::Holding* holding = account.find(symbol);
        if (holding != nullptr) {
            return holding;
        }
    }
    return nullptr;
}

std::optional<Price> held_price(const Prepared& prepared, std::size_t index, const std::string& symbol) {
    const oop::Holding* holding = held(prepared.real[index], symbol);
    for (const oop::SecurityInfo& security : prepared.securities) {
        if (holding == nullptr && security.symbol == symbol && !security.formerly.empty()) {
            holding = held(prepared.real[index], security.formerly);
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
    if (latest && (days(target) - days(latest->date)).count() <= allowed_days) {
        return latest->price;
    }
    return std::nullopt;
}

std::optional<Price> nearest(const PriceTable& table, const std::string& symbol, Date target, int allowed_days) {
    const auto found = table.find(symbol);
    if (found == table.end()) {
        return std::nullopt;
    }
    std::optional<PricePoint> best;
    std::int64_t best_gap = 0;
    for (const PricePoint& point : found->second) {
        std::int64_t gap = (days(target) - days(point.date)).count();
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

std::optional<Price> reference_price(const Prepared& prepared, const std::string& symbol, Date date) {
    const std::optional<Price> published = latest_published(prepared.published, symbol, date, alias_reference_days);
    if (published) {
        return published;
    }
    for (std::size_t i = 0; i < prepared.real_dates.size(); ++i) {
        const std::int64_t gap = magnitude((days(prepared.real_dates[i]) - days(date)).count());
        if (gap <= alias_reference_days) {
            const std::optional<Price> price = held_price(prepared, i, symbol);
            if (price) {
                return price;
            }
        }
    }
    return std::nullopt;
}

std::optional<Price> price_at(const Prepared& prepared, const std::string& symbol, Date target) {
    const std::optional<Price> published = latest_published(prepared.published, symbol, target, stale_price_days);
    if (published) {
        return published;
    }
    const std::optional<Price> traded = nearest(prepared.implied, symbol, target, implied_price_days);
    if (traded) {
        return traded;
    }
    std::optional<std::pair<Date, Price>> before;
    std::optional<std::pair<Date, Price>> after;
    for (std::size_t i = 0; i < prepared.real_dates.size(); ++i) {
        const std::optional<Price> price = held_price(prepared, i, symbol);
        if (!price) {
            continue;
        }
        if (!(target < prepared.real_dates[i])) {
            before = std::pair{prepared.real_dates[i], *price};
        } else if (!after) {
            after = std::pair{prepared.real_dates[i], *price};
        }
    }
    if (before && after) {
        const double span = (days(after->first) - days(before->first)).count();
        const double along = (days(target) - days(before->first)).count();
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

std::string category_of(const Prepared& prepared, std::string symbol) {
    for (int depth = 0; depth < successor_depth; ++depth) {
        for (const oop::SecurityInfo& security : prepared.securities) {
            if (security.symbol == symbol && prepared.scheme.find(security.category) != nullptr &&
                security.category != "Uncategorized") {
                return security.category;
            }
        }
        for (std::size_t i = prepared.real.size(); i-- > 0;) {
            const oop::Holding* holding = held(prepared.real[i], symbol);
            if (holding != nullptr) {
                return holding->category();
            }
        }
        const auto next = prepared.successors.find(symbol);
        if (next == prepared.successors.end()) {
            break;
        }
        symbol = next->second;
    }
    return "Uncategorized";
}

std::string name_of(const Prepared& prepared, const std::string& symbol, const std::string& fallback) {
    for (std::size_t i = prepared.real.size(); i-- > 0;) {
        const oop::Holding* holding = held(prepared.real[i], symbol);
        if (holding != nullptr && !holding->name().empty()) {
            return holding->name();
        }
    }
    return fallback.empty() ? symbol : fallback;
}

State state_of(const Prepared& prepared, const oop::Portfolio& portfolio) {
    State state;
    for (const std::string& name : prepared.cash_accounts) {
        if (portfolio.find_account(name) != nullptr) {
            state.cash[name] = Money{};
        }
    }
    for (const oop::Account& account : portfolio.accounts()) {
        for (const std::unique_ptr<oop::Holding>& holding : account.holdings()) {
            if (holding->shares()) {
                Position& position =
                    state.shares[{account.name(), current_symbol(prepared.securities, holding->symbol())}];
                position.name = holding->name();
                position.shares += holding->shares()->ten_thousandths;
            } else if (holding->symbol() == "CASH") {
                state.cash[account.name()] = holding->value();
            } else {
                state.fixed[{account.name(), holding->symbol()}] = holding->value();
            }
        }
    }
    return state;
}

State rewind(const Prepared& prepared, Date target) {
    State state = state_of(prepared, prepared.real.back());
    for (const Transaction& transaction : prepared.transactions) {
        if (!(target < transaction.date) || prepared.real_dates.back() < transaction.date) {
            continue;
        }
        if (!transaction.symbol.empty() && transaction.units != 0) {
            state.shares[{transaction.account, transaction.symbol}].shares -= transaction.units;
        }
        const auto cash = state.cash.find(transaction.account);
        if (cash != state.cash.end()) {
            cash->second = cash->second - transaction.amount;
        }
    }
    return state;
}

std::expected<void, std::string> remember_alias(const std::filesystem::path& data_dir, const std::string& symbol,
                                                const std::string& code, const std::string& category) {
    const std::filesystem::path path = data_dir / "securities.csv";
    if (!std::filesystem::exists(path)) {
        std::ofstream file{path};
        file << "symbol,category,note,formerly,import_symbol\n";
    }
    auto table = read_csv(path);
    if (!table) {
        return std::unexpected(table.error());
    }
    if (!table->column("import_symbol")) {
        table->header.push_back("import_symbol");
        for (std::vector<std::string>& cells : table->rows) {
            cells.push_back("");
        }
    }
    const auto columns = table->columns({"symbol", "category", "import_symbol"});
    if (!columns) {
        return std::unexpected("securities: " + columns.error());
    }
    for (std::vector<std::string>& cells : table->rows) {
        if (cells[(*columns)[0]] == symbol) {
            std::string& aliases = cells[(*columns)[2]];
            aliases += aliases.empty() ? code : "|" + code;
            return write_csv(path, *table);
        }
    }
    std::vector<std::string> cells(table->header.size());
    cells[(*columns)[0]] = symbol;
    cells[(*columns)[1]] = category;
    cells[(*columns)[2]] = code;
    table->rows.push_back(cells);
    return write_csv(path, *table);
}

bool matches_by_price(const Prepared& prepared, const std::string& account, const std::string& code,
                      const std::string& candidate) {
    std::size_t compared = 0;
    std::int64_t rebuilt = 0;
    const oop::Account* holder = prepared.real.back().find_account(account);
    const oop::Holding* holding = holder != nullptr ? holder->find(candidate) : nullptr;
    if (holding == nullptr || !holding->shares()) {
        return false;
    }
    rebuilt = holding->shares()->ten_thousandths;
    for (const Transaction& transaction : prepared.transactions) {
        if (transaction.account != account || transaction.symbol != code) {
            continue;
        }
        if (!(prepared.real_dates.back() < transaction.date)) {
            rebuilt -= transaction.units;
            if (rebuilt < -share_tolerance) {
                return false;
            }
        }
        const std::optional<Price> traded = implied_price(transaction);
        const std::optional<Price> reference = reference_price(prepared, candidate, transaction.date);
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

void resolve_codes(Prepared& prepared, const std::filesystem::path& data_dir, bool persist) {
    std::map<Key, std::set<std::string>> own;
    for (const Transaction& transaction : prepared.transactions) {
        if (!transaction.symbol.empty() && transaction.units != 0) {
            own[{transaction.account, transaction.symbol}];
        }
    }

    std::map<Key, std::vector<std::string>> claims;
    for (const auto& [key, unused] : own) {
        const std::string& account = key.first;
        const std::string& code = key.second;
        bool is_known = false;
        for (const oop::Portfolio& portfolio : prepared.real) {
            is_known = is_known || held(portfolio, code) != nullptr;
        }
        const oop::Account* holder = prepared.real.back().find_account(account);
        if (is_known || holder == nullptr) {
            continue;
        }
        for (const std::unique_ptr<oop::Holding>& holding : holder->holdings()) {
            const std::string candidate = current_symbol(prepared.securities, holding->symbol());
            if (own.find({account, candidate}) == own.end() &&
                matches_by_price(prepared, account, code, holding->symbol())) {
                claims[{account, candidate}].push_back(code);
            }
        }
    }

    std::map<std::string, std::string> learned;
    for (const auto& [key, codes] : claims) {
        if (codes.size() != 1) {
            prepared.notes.push_back(std::format(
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
            learned[codes[0]] = key.second;
        }
    }
    for (const auto& [code, symbol] : learned) {
        for (Transaction& transaction : prepared.transactions) {
            if (transaction.symbol == code) {
                transaction.symbol = symbol;
            }
        }
        prepared.notes.push_back(std::format(
            "{} in the transactions is {}: every price it traded at agrees and its units add up to the holding",
            code, symbol));
        if (persist) {
            const auto saved = remember_alias(data_dir, symbol, code, category_of(prepared, symbol));
            if (saved) {
                const auto reloaded = oop::read_securities(data_dir);
                if (reloaded) {
                    prepared.securities = *reloaded;
                }
            }
        }
    }
}

void drop_cash_equivalents(Prepared& prepared) {
    std::map<std::string, bool> trades_at_one;
    for (const Transaction& transaction : prepared.transactions) {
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
        for (const oop::Portfolio& portfolio : prepared.real) {
            is_held = is_held || held(portfolio, symbol) != nullptr;
        }
        if (!at_one || is_held) {
            continue;
        }
        for (Transaction& transaction : prepared.transactions) {
            if (transaction.symbol == symbol) {
                transaction.units = 0;
            }
        }
        prepared.notes.push_back(
            std::format("{} only ever trades at exactly $1.00 a unit, so it is treated as cash", symbol));
    }
}

void find_successors(Prepared& prepared) {
    for (const Transaction& out : prepared.transactions) {
        if (out.type != "EXCHANGEOUT" || out.symbol.empty()) {
            continue;
        }
        std::vector<std::string> matches;
        for (const Transaction& in : prepared.transactions) {
            if (in.type == "EXCHANGEIN" && in.account == out.account && in.date == out.date &&
                magnitude(in.amount.cents) == magnitude(out.amount.cents) && in.symbol != out.symbol) {
                add_once(matches, in.symbol);
            }
        }
        if (matches.size() != 1 || prepared.successors.find(out.symbol) != prepared.successors.end()) {
            continue;
        }
        prepared.successors[out.symbol] = matches[0];
        prepared.notes.push_back(std::format("{} was exchanged into {} on {}; it is shown under that holding's label",
                                             out.symbol, matches[0], format_date(out.date)));
    }
}

std::expected<Prepared, std::string> prepare(const std::filesystem::path& data_dir, bool persist) {
    Prepared prepared;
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
    prepared.real_dates = *real_dates;
    if (std::filesystem::exists(data_dir / "securities.csv")) {
        const auto loaded = oop::read_securities(data_dir);
        if (!loaded) {
            return std::unexpected(loaded.error());
        }
        prepared.securities = *loaded;
    }
    auto transactions = read_transactions(data_dir);
    if (!transactions) {
        return std::unexpected(transactions.error());
    }
    for (Transaction& transaction : *transactions) {
        if (!transaction.symbol.empty()) {
            transaction.symbol = current_symbol(prepared.securities, transaction.symbol);
        }
    }
    prepared.transactions = std::move(*transactions);
    auto published = read_prices(data_dir);
    if (!published) {
        return std::unexpected(published.error());
    }
    prepared.published = std::move(*published);

    if (persist && scheme->find("Uncategorized") == nullptr) {
        std::ofstream file{data_dir / "categories.csv", std::ios::app};
        file << "Uncategorized,,\n";
        file.close();
        scheme = oop::read_categories(data_dir);
        if (!scheme) {
            return std::unexpected(scheme.error());
        }
    }
    prepared.scheme = std::move(*scheme);
    for (Date date : prepared.real_dates) {
        auto portfolio = oop::read_snapshot(data_dir, prepared.scheme, date);
        if (!portfolio) {
            return std::unexpected(portfolio.error());
        }
        prepared.real.push_back(std::move(*portfolio));
    }

    resolve_codes(prepared, data_dir, persist);
    drop_cash_equivalents(prepared);
    find_successors(prepared);

    for (const Transaction& transaction : prepared.transactions) {
        add_once(prepared.covered_accounts, transaction.account);
        const std::optional<Price> price = transaction.symbol.empty() ? std::nullopt : implied_price(transaction);
        if (price) {
            prepared.implied[transaction.symbol].push_back(PricePoint{transaction.date, *price});
        }
    }
    for (const oop::Portfolio& portfolio : prepared.real) {
        for (const oop::Account& account : portfolio.accounts()) {
            if (account.find("CASH") != nullptr) {
                add_once(prepared.cash_accounts, account.name());
            }
        }
    }
    for (const oop::Account& account : prepared.real.back().accounts()) {
        if (!account.holdings().empty() && !contains(prepared.covered_accounts, account.name())) {
            prepared.notes.push_back(
                std::format("{} has no transaction history, so its share counts are held steady", account.name()));
        }
    }
    return prepared;
}

struct Validation {
    std::vector<ShareMismatch> mismatches;
    std::vector<std::string> late_postings;
};

std::int64_t units_dated(const Prepared& prepared, Date date, const Key& key) {
    std::int64_t units = 0;
    for (const Transaction& transaction : prepared.transactions) {
        if (transaction.date == date && transaction.account == key.first && transaction.symbol == key.second) {
            units += transaction.units;
        }
    }
    return units;
}

Money cash_dated(const Prepared& prepared, Date date, const std::string& account) {
    Money amount;
    for (const Transaction& transaction : prepared.transactions) {
        if (transaction.date == date && transaction.account == account) {
            amount = amount + transaction.amount;
        }
    }
    return amount;
}

Validation validate(const Prepared& prepared) {
    Validation validation;
    for (std::size_t i = 0; i + 1 < prepared.real.size(); ++i) {
        const Date snapshot = prepared.real_dates[i];
        const std::string date = format_date(snapshot);
        const State actual = state_of(prepared, prepared.real[i]);
        const State rebuilt = rewind(prepared, snapshot);

        for (const auto& [name, cash] : actual.cash) {
            const auto found = rebuilt.cash.find(name);
            if (found == rebuilt.cash.end() || !contains(prepared.covered_accounts, name) ||
                magnitude((cash - found->second).cents) <= cash_tolerance_cents) {
                continue;
            }
            const Money same_day = cash_dated(prepared, snapshot, name);
            if (same_day != Money{} &&
                magnitude((cash - (found->second - same_day)).cents) <= cash_tolerance_cents) {
                validation.late_postings.push_back(
                    std::format("{} cash: {} dated {} posted after that day's snapshot was taken", name,
                                plain_money(same_day), date));
                continue;
            }
            validation.mismatches.push_back(
                ShareMismatch{date, name, "CASH", plain_money(cash), plain_money(found->second)});
        }
        std::map<Key, std::pair<std::int64_t, std::int64_t>> both;
        for (const auto& [key, position] : actual.shares) {
            both[key].first = position.shares;
        }
        for (const auto& [key, position] : rebuilt.shares) {
            both[key].second = position.shares;
        }
        for (const auto& [key, counts] : both) {
            const bool is_comparable =
                contains(prepared.covered_accounts, key.first) && actual.fixed.find(key) == actual.fixed.end();
            if (!is_comparable || magnitude(counts.first - counts.second) <= share_tolerance) {
                continue;
            }
            const std::int64_t same_day = units_dated(prepared, snapshot, key);
            if (same_day != 0 && magnitude(counts.first - (counts.second - same_day)) <= share_tolerance) {
                validation.late_postings.push_back(
                    std::format("{} in {}: {} shares dated {} posted after that day's snapshot was taken",
                                key.second, key.first, plain_quantity(Quantity{same_day}), date));
                continue;
            }
            validation.mismatches.push_back(ShareMismatch{date, key.first, key.second,
                                                          plain_quantity(Quantity{counts.first}),
                                                          plain_quantity(Quantity{counts.second})});
        }
    }
    return validation;
}

std::expected<oop::Portfolio, std::string> rebuild_week(const Prepared& prepared, const CsvTable& accounts,
                                                        Date target, std::vector<std::string>& notes) {
    CsvTable no_holdings;
    no_holdings.header = {"account", "symbol", "name", "category", "shares", "price", "value", "note"};
    auto portfolio = oop::load_portfolio(accounts, no_holdings, prepared.scheme, target);
    if (!portfolio) {
        return std::unexpected(portfolio.error());
    }
    const State state = rewind(prepared, target);

    for (const auto& [key, position] : state.shares) {
        oop::Account* account = portfolio->find_account(key.first);
        if (account == nullptr || magnitude(position.shares) <= share_tolerance) {
            continue;
        }
        if (position.shares < 0) {
            add_once(notes, std::format("{} in {} rebuilds to a negative share count in some weeks, so transactions "
                                        "are missing; it is left out of those weeks",
                                        key.second, key.first));
            continue;
        }
        std::optional<Price> price = price_at(prepared, key.second, target);
        if (!price) {
            price = nearest(prepared.implied, key.second, target, std::numeric_limits<int>::max());
            if (price) {
                add_once(notes, std::format("{} has no price near some weeks; it is held at the price of your "
                                            "nearest transaction in it",
                                            key.second));
            }
        }
        if (!price) {
            add_once(notes, std::format("{} has no price available, so it is left out", key.second));
            continue;
        }
        if (prepared.published.find(key.second) == prepared.published.end()) {
            add_once(notes, std::format("{} is not publicly priced (typical of a retirement-plan fund); it is priced "
                                        "from what your own transactions in it cost",
                                        key.second));
        }
        account->add(std::make_unique<oop::SharePosition>(key.second, name_of(prepared, key.second, position.name),
                                                          category_of(prepared, key.second), "",
                                                          Quantity{position.shares}, *price));
    }
    for (const auto& [name, cash] : state.cash) {
        oop::Account* account = portfolio->find_account(name);
        if (account == nullptr || cash == Money{}) {
            continue;
        }
        if (cash < Money{}) {
            add_once(notes, std::format("{} cash rebuilds to a negative balance in some weeks, so its cash history "
                                        "is incomplete; it is shown as zero in those weeks",
                                        name));
            continue;
        }
        account->add(std::make_unique<oop::ValueHolding>("CASH", "Cash", category_of(prepared, "CASH"), "", cash));
    }
    for (const auto& [key, value] : state.fixed) {
        oop::Account* account = portfolio->find_account(key.first);
        if (account != nullptr) {
            account->add(std::make_unique<oop::ValueHolding>(key.second, name_of(prepared, key.second, key.second),
                                                             category_of(prepared, key.second), "", value));
        }
    }
    return portfolio;
}

struct PositionGain {
    std::string account;
    std::string symbol;
    Money start;
    Money end;
    double net_in = 0.0;
    double weighted_in = 0.0;
};

bool is_deposit(const Transaction& transaction) {
    return transaction.type == "CONTRIBUTION" || transaction.type == "WITHDRAWAL" || transaction.type == "TRANSFER";
}

bool is_income(const Transaction& transaction) {
    return transaction.type == "DIVIDEND" || transaction.type == "INTEREST" ||
           transaction.type == "CAPITAL_GAINS_LONG" || transaction.type == "CAPITAL_GAINS_SHORT" ||
           transaction.type == "SUBSTITUTE_DIVIDEND";
}

bool moves_shares(const Transaction& transaction) {
    return transaction.type == "BUY" || transaction.type == "SELL" || transaction.type == "EXCHANGEIN" ||
           transaction.type == "EXCHANGEOUT" || is_deposit(transaction);
}

double money_into_position(const Transaction& transaction) {
    const double amount = static_cast<double>(magnitude(transaction.amount.cents));
    if (transaction.units != 0) {
        if (!moves_shares(transaction)) {
            return 0.0;
        }
        return transaction.units > 0 ? amount : -amount;
    }
    if (is_deposit(transaction) || transaction.type == "REALIZEDGAINLOSS") {
        return 0.0;
    }
    return -static_cast<double>(transaction.amount.cents);
}

void add_values(std::map<Key, PositionGain>& positions, const Prepared& prepared, const oop::Portfolio& portfolio,
                bool is_start) {
    for (const oop::Account& account : portfolio.accounts()) {
        for (const std::unique_ptr<oop::Holding>& holding : account.holdings()) {
            const std::string symbol = current_symbol(prepared.securities, holding->symbol());
            PositionGain& position = positions[{account.name(), symbol}];
            position.account = account.name();
            position.symbol = symbol;
            if (is_start) {
                position.start += holding->value();
            } else {
                position.end += holding->value();
            }
        }
    }
}

struct GainCell {
    double gain = 0.0;
    double base = 0.0;
};

void add_cell(std::vector<std::string>& labels, std::vector<std::vector<GainCell>>& cells, const std::string& label,
              std::size_t period, std::size_t periods, double gain, double base) {
    std::size_t row = std::find(labels.begin(), labels.end(), label) - labels.begin();
    if (row == labels.size()) {
        labels.push_back(label);
        cells.push_back(std::vector<GainCell>(periods));
    }
    cells[row][period].gain += gain;
    cells[row][period].base += base;
}

std::expected<oop::Portfolio, std::string> held_on(const Prepared& prepared, const std::filesystem::path& data_dir,
                                                   const CsvTable& accounts, Date date) {
    if (std::find(prepared.real_dates.begin(), prepared.real_dates.end(), date) != prepared.real_dates.end()) {
        return oop::read_snapshot(data_dir, prepared.scheme, date);
    }
    std::vector<std::string> notes;
    return rebuild_week(prepared, accounts, date, notes);
}

Date covered_from(const Prepared& prepared, const std::filesystem::path& data_dir) {
    const auto estimated = oop::list_snapshots(data_dir, "estimates");
    if (estimated && !estimated->empty() && estimated->front() < prepared.real_dates.front()) {
        return Date{days(estimated->front()) - std::chrono::days{6}};
    }
    return prepared.real_dates.front();
}

std::map<std::string, double> value_by_broker(const oop::Portfolio& portfolio) {
    std::map<std::string, double> values;
    for (const oop::Account& account : portfolio.accounts()) {
        values[account.broker()] += static_cast<double>(account.value().cents);
    }
    return values;
}

struct Earnings {
    std::map<Key, GainCell> holdings;
    Money without_holdings;
};

Earnings earned_between(const Prepared& prepared, const oop::Portfolio& start, const oop::Portfolio& finish, Date from,
                        Date to) {
    const oop::Portfolio& latest = prepared.real.back();
    Earnings earnings;
    std::map<Key, PositionGain> positions;
    add_values(positions, prepared, start, true);
    add_values(positions, prepared, finish, false);
    for (const auto& [key, position] : positions) {
        if (latest.find_account(position.account) != nullptr) {
            earnings.without_holdings = earnings.without_holdings + position.end - position.start;
        }
    }

    const double span = static_cast<double>((days(to) - days(from)).count());
    std::map<std::string, GainCell> account_flows;
    for (const Transaction& transaction : prepared.transactions) {
        if (!(from < transaction.date) || to < transaction.date) {
            continue;
        }
        const double weight = span > 0 ? (days(to) - days(transaction.date)).count() / span : 0.0;
        if (is_deposit(transaction)) {
            GainCell& flow = account_flows[transaction.account];
            flow.gain += transaction.amount.cents;
            flow.base += transaction.amount.cents * weight;
            if (latest.find_account(transaction.account) != nullptr) {
                earnings.without_holdings = earnings.without_holdings - transaction.amount;
            }
        }
        if (transaction.symbol.empty()) {
            continue;
        }
        const Key key{transaction.account, transaction.symbol};
        auto found = positions.find(key);
        if (found == positions.end() && transaction.units == 0) {
            continue;
        }
        if (found == positions.end()) {
            found = positions.emplace(key, PositionGain{transaction.account, transaction.symbol, {}, {}}).first;
        }
        const double into = money_into_position(transaction);
        found->second.net_in += into;
        found->second.weighted_in += into * weight;
    }

    for (const auto& [key, position] : positions) {
        if (latest.find_account(position.account) == nullptr) {
            continue;
        }
        GainCell& rest = earnings.holdings[{position.account, "CASH"}];
        if (position.symbol == "CASH") {
            rest.gain += position.end.cents - position.start.cents;
            rest.base += position.start.cents;
            continue;
        }
        rest.gain += position.net_in;
        rest.base -= position.weighted_in;
        GainCell& cell = earnings.holdings[key];
        cell.gain += position.end.cents - position.start.cents - position.net_in;
        cell.base += position.start.cents + position.weighted_in;
    }
    for (const auto& [account, flow] : account_flows) {
        const auto rest = earnings.holdings.find({account, "CASH"});
        if (rest != earnings.holdings.end()) {
            rest->second.gain -= flow.gain;
            rest->second.base += flow.base;
        }
    }
    return earnings;
}

Date months_before(Date date, int months) {
    const std::chrono::year_month month = std::chrono::year_month{date.year(), date.month()} - std::chrono::months{months};
    const Date same_day{month.year(), month.month(), date.day()};
    if (same_day.ok()) {
        return same_day;
    }
    return Date{std::chrono::sys_days{std::chrono::year_month_day_last{month.year(), month.month() / std::chrono::last}}};
}

GainRow to_row(const std::string& label, Money value, const std::vector<GainCell>& cells) {
    GainRow row{label, value, {}, {}};
    for (const GainCell& cell : cells) {
        row.gain.push_back(Money{std::llround(cell.gain)});
        row.rate_bp.push_back(cell.base >= smallest_rate_base_cents
                                  ? std::optional<std::int64_t>{std::llround(cell.gain / cell.base * 10'000)}
                                  : std::nullopt);
    }
    return row;
}

}

std::expected<GainReport, std::string> gains(const std::filesystem::path& data_dir) {
    const auto prepared = prepare(data_dir, false);
    if (!prepared) {
        return std::unexpected(prepared.error());
    }
    const auto accounts = read_csv(data_dir / "accounts.csv");
    if (!accounts) {
        return std::unexpected(accounts.error());
    }
    const Date end = prepared->real_dates.back();
    const oop::Portfolio& latest = prepared->real.back();
    const Date covered = covered_from(*prepared, data_dir);

    GainReport report;
    report.to = end;
    const Date last_year_end{end.year() - std::chrono::years{1}, std::chrono::December, std::chrono::day{31}};
    const GainPeriod candidates[] = {{"1 month", months_before(end, 1)},
                                     {"3 months", months_before(end, 3)},
                                     {"6 months", months_before(end, 6)},
                                     {"Year to date", last_year_end},
                                     {"1 year", months_before(end, 12)}};
    for (const GainPeriod& period : candidates) {
        if (!(period.from < covered)) {
            report.periods.push_back(period);
        }
    }

    if (report.periods.empty()) {
        return report;
    }

    std::vector<std::string> account_labels;
    std::vector<std::vector<GainCell>> account_cells;
    std::vector<std::string> category_labels;
    std::vector<std::vector<GainCell>> category_cells;
    std::map<Key, std::vector<GainCell>> holding_cells;
    std::vector<GainCell> total(report.periods.size());
    for (const oop::Account& account : latest.accounts()) {
        if (!account.holdings().empty()) {
            add_cell(account_labels, account_cells, account.name(), 0, report.periods.size(), 0.0, 0.0);
        }
    }
    for (const oop::Category& category : prepared->scheme.categories()) {
        add_cell(category_labels, category_cells, category.name, 0, report.periods.size(), 0.0, 0.0);
    }

    for (std::size_t period = 0; period < report.periods.size(); ++period) {
        const Date from = report.periods[period].from;
        const auto start = held_on(*prepared, data_dir, *accounts, from);
        if (!start) {
            return std::unexpected(start.error());
        }
        const Earnings earnings = earned_between(*prepared, *start, latest, from, end);
        report.portfolio_gain.push_back(earnings.without_holdings);
        for (const auto& [key, cell] : earnings.holdings) {
            std::vector<GainCell>& cells = holding_cells[key];
            cells.resize(report.periods.size());
            cells[period] = cell;
            add_cell(account_labels, account_cells, key.first, period, report.periods.size(), cell.gain, cell.base);
            add_cell(category_labels, category_cells, category_of(*prepared, key.second), period,
                     report.periods.size(), cell.gain, cell.base);
            total[period].gain += cell.gain;
            total[period].base += cell.base;
        }
    }

    for (std::size_t row = 0; row < account_labels.size(); ++row) {
        const oop::Account* account = latest.find_account(account_labels[row]);
        report.accounts.push_back(
            to_row(account_labels[row], account != nullptr ? account->value() : Money{}, account_cells[row]));
    }
    const std::vector<oop::Slice> slices = oop::by_category(latest, prepared->scheme);
    for (std::size_t row = 0; row < category_labels.size(); ++row) {
        Money value;
        bool is_used = false;
        for (const oop::Slice& slice : slices) {
            if (slice.label == category_labels[row]) {
                value = slice.value;
            }
        }
        for (const GainCell& cell : category_cells[row]) {
            is_used = is_used || cell.gain != 0.0 || cell.base != 0.0;
        }
        if (is_used || value != Money{}) {
            report.labels.push_back(to_row(category_labels[row], value, category_cells[row]));
        }
    }
    for (const auto& [key, cells] : holding_cells) {
        Money value;
        const oop::Account* account = latest.find_account(key.first);
        for (const std::unique_ptr<oop::Holding>& holding : account->holdings()) {
            if (current_symbol(prepared->securities, holding->symbol()) == key.second) {
                value += holding->value();
            }
        }
        bool is_used = value != Money{};
        for (const GainCell& cell : cells) {
            is_used = is_used || std::llround(cell.gain) != 0;
        }
        if (is_used) {
            report.holdings.push_back(HoldingGain{key.first, category_of(*prepared, key.second),
                                                  to_row(key.second == "CASH" ? "Cash" : key.second, value, cells)});
        }
    }
    report.total = to_row("Everything", latest.value(), total);
    return report;
}

std::expected<oop::Portfolio, std::string> portfolio_on(const std::filesystem::path& data_dir, Date date) {
    const auto prepared = prepare(data_dir, false);
    if (!prepared) {
        return std::unexpected(prepared.error());
    }
    const auto accounts = read_csv(data_dir / "accounts.csv");
    if (!accounts) {
        return std::unexpected(accounts.error());
    }
    return held_on(*prepared, data_dir, *accounts, date);
}

std::expected<std::vector<YearFacts>, std::string> year_facts(const std::filesystem::path& data_dir) {
    const auto prepared = prepare(data_dir, false);
    if (!prepared) {
        return std::unexpected(prepared.error());
    }
    const auto accounts = read_csv(data_dir / "accounts.csv");
    if (!accounts) {
        return std::unexpected(accounts.error());
    }
    const Date covered = covered_from(*prepared, data_dir);
    const Date latest = prepared->real_dates.back();
    const auto year_end = [](std::chrono::year year) { return Date{year, std::chrono::December, std::chrono::day{31}}; };

    std::vector<YearFacts> result;
    for (std::chrono::year year = covered.year(); year <= latest.year(); ++year) {
        const Date first = year_end(year - std::chrono::years{1});
        const Date last = std::min(year_end(year), latest);
        if (first < covered) {
            continue;
        }
        std::vector<Date> stops;
        for (std::chrono::sys_days day = days(first) + std::chrono::days{1}; day < days(last);
             day += std::chrono::days{1}) {
            if (std::chrono::weekday{day} == std::chrono::Friday) {
                stops.push_back(Date{day});
            }
        }
        stops.push_back(last);

        auto held = held_on(*prepared, data_dir, *accounts, first);
        if (!held) {
            return std::unexpected(held.error());
        }
        YearFacts facts{static_cast<int>(year), last, held->value(), {}, {}, {}};
        std::map<std::string, double> growth;
        Date from = first;
        for (Date stop : stops) {
            auto next = held_on(*prepared, data_dir, *accounts, stop);
            if (!next) {
                return std::unexpected(next.error());
            }
            std::map<std::string, double> deposited;
            for (const Transaction& transaction : prepared->transactions) {
                const oop::Account* account = next->find_account(transaction.account);
                if (!is_deposit(transaction) || account == nullptr || !(from < transaction.date) ||
                    stop < transaction.date) {
                    continue;
                }
                deposited[account->broker()] += transaction.amount.cents;
                facts.deposits[account->name()] += transaction.amount;
            }
            const std::map<std::string, double> before = value_by_broker(*held);
            for (const auto& [broker, value] : value_by_broker(*next)) {
                const auto earlier = before.find(broker);
                const double start = earlier == before.end() ? 0.0 : earlier->second;
                const double base = start + deposited[broker] / 2.0;
                double& level = growth.emplace(broker, 1.0).first->second;
                level *= base > 0.0 ? 1.0 + (value - start - deposited[broker]) / base : 1.0;
            }
            facts.closing = next->value();
            *held = std::move(*next);
            from = stop;
        }
        for (const auto& [broker, level] : growth) {
            facts.broker_return_bp[broker] = std::llround((level - 1.0) * 10'000);
        }
        result.push_back(std::move(facts));
    }
    return result;
}

std::expected<SwingReport, std::string> swings(const std::filesystem::path& data_dir, Date from) {
    const auto prepared = prepare(data_dir, false);
    if (!prepared) {
        return std::unexpected(prepared.error());
    }
    const auto accounts = read_csv(data_dir / "accounts.csv");
    if (!accounts) {
        return std::unexpected(accounts.error());
    }
    std::chrono::sys_days friday = days(from);
    while (std::chrono::weekday{friday} != std::chrono::Friday) {
        friday += std::chrono::days{1};
    }
    const std::chrono::sys_days last = days(prepared->real_dates.back());

    SwingReport report;
    if (last < friday || static_cast<std::size_t>((last - friday).count() / 7) < fewest_risk_weeks) {
        return report;
    }
    std::vector<double> returns;
    std::map<std::string, std::vector<double>> pieces;
    std::map<std::string, double> money;
    auto start = held_on(*prepared, data_dir, *accounts, Date{friday});
    if (!start) {
        return std::unexpected(start.error());
    }
    for (; friday + std::chrono::days{7} <= last; friday += std::chrono::days{7}) {
        const Date next{friday + std::chrono::days{7}};
        auto finish = held_on(*prepared, data_dir, *accounts, next);
        if (!finish) {
            return std::unexpected(finish.error());
        }
        const Earnings earnings = earned_between(*prepared, *start, *finish, Date{friday}, next);
        GainCell whole;
        for (const auto& [key, cell] : earnings.holdings) {
            whole.gain += cell.gain;
            whole.base += cell.base;
        }
        if (!(whole.base > 0.0)) {
            return SwingReport{};
        }
        for (const auto& [key, cell] : earnings.holdings) {
            std::vector<double>& piece = pieces[key.second];
            piece.resize(returns.size() + 1, 0.0);
            piece.back() += cell.gain / whole.base;
            money[key.second] += cell.base / whole.base;
        }
        returns.push_back(whole.gain / whole.base);
        *start = std::move(*finish);
    }

    double average = 0.0;
    for (double value : returns) {
        average += value / returns.size();
    }
    double variance = 0.0;
    for (double value : returns) {
        variance += (value - average) * (value - average);
    }
    if (!(variance > 0.0)) {
        return report;
    }
    report.weeks = returns.size();
    std::map<std::string, std::pair<double, double>> labels;
    for (auto& [symbol, piece] : pieces) {
        piece.resize(returns.size(), 0.0);
        double together = 0.0;
        for (std::size_t week = 0; week < returns.size(); ++week) {
            together += piece[week] * (returns[week] - average);
        }
        const double share = together / variance;
        const double held = money[symbol] / returns.size();
        const std::string category = category_of(*prepared, symbol);
        labels[category].first += held;
        labels[category].second += share;
        report.holdings.push_back(SwingShare{category, symbol == "CASH" ? "Cash" : symbol,
                                             std::llround(held * 10'000), std::llround(share * 10'000)});
    }
    for (const auto& [category, shares] : labels) {
        report.labels.push_back(SwingShare{category, category, std::llround(shares.first * 10'000),
                                           std::llround(shares.second * 10'000)});
    }
    const auto biggest_first = [](const SwingShare& a, const SwingShare& b) { return a.swing_bp > b.swing_bp; };
    std::sort(report.labels.begin(), report.labels.end(), biggest_first);
    std::sort(report.holdings.begin(), report.holdings.end(), biggest_first);
    return report;
}

std::expected<std::vector<Distribution>, std::string> distributions(const std::filesystem::path& data_dir, Date from,
                                                                    Date to) {
    const auto prepared = prepare(data_dir, false);
    if (!prepared) {
        return std::unexpected(prepared.error());
    }
    std::map<Key, Distribution> found;
    for (const Transaction& paid : prepared->transactions) {
        if (!is_income(paid) || paid.symbol.empty() || !(from < paid.date) || to < paid.date) {
            continue;
        }
        Distribution& distribution = found[{paid.account, paid.symbol}];
        distribution.account = paid.account;
        distribution.symbol = paid.symbol;
        distribution.amount += paid.amount;
        distribution.reinvested_ten_thousandths += paid.units;
        for (const Transaction& bought : prepared->transactions) {
            if (paid.units == 0 && bought.type == "BUY" && bought.date == paid.date &&
                bought.account == paid.account && bought.symbol == paid.symbol &&
                bought.amount.cents == -paid.amount.cents) {
                distribution.reinvested_ten_thousandths += bought.units;
                break;
            }
        }
    }
    std::vector<Distribution> result;
    for (const auto& [key, distribution] : found) {
        result.push_back(distribution);
    }
    return result;
}

bool has_history(const std::filesystem::path& data_dir) {
    return std::filesystem::exists(data_dir / "history" / "transactions.csv");
}

std::expected<MoneyHistory, std::string> money_history(const std::filesystem::path& data_dir) {
    const auto transactions = read_transactions(data_dir);
    if (!transactions) {
        return std::unexpected(transactions.error());
    }
    const std::string_view deposits[] = {"CONTRIBUTION", "WITHDRAWAL", "TRANSFER"};
    const std::string_view income[] = {"DIVIDEND", "INTEREST", "CAPITAL_GAINS_LONG", "CAPITAL_GAINS_SHORT",
                                       "SUBSTITUTE_DIVIDEND"};
    MoneyHistory history;
    for (const Transaction& transaction : *transactions) {
        if (!history.first || transaction.date < *history.first) {
            history.first = transaction.date;
        }
        if (transaction.amount == Money{}) {
            continue;
        }
        if (std::find(std::begin(deposits), std::end(deposits), transaction.type) != std::end(deposits)) {
            history.moves.push_back(
                MoneyMove{transaction.date, transaction.account, MoveKind::Deposit, transaction.amount});
        } else if (std::find(std::begin(income), std::end(income), transaction.type) != std::end(income)) {
            history.moves.push_back(
                MoneyMove{transaction.date, transaction.account, MoveKind::Income, transaction.amount});
        }
    }
    return history;
}

std::expected<HistoryCheck, std::string> check_history(const std::filesystem::path& data_dir) {
    const auto prepared = prepare(data_dir, false);
    if (!prepared) {
        return std::unexpected(prepared.error());
    }
    Validation validation = validate(*prepared);
    HistoryCheck check{prepared->transactions.size(), prepared->real.size() - 1, std::move(validation.mismatches),
                       std::move(validation.late_postings), {}, {}};
    const auto weeks = oop::list_snapshots(data_dir, "estimates");
    if (!weeks) {
        return check;
    }
    for (Date week : *weeks) {
        const State state = rewind(*prepared, week);
        for (const auto& [key, position] : state.shares) {
            if (magnitude(position.shares) <= share_tolerance ||
                prepared->real.back().find_account(key.first) == nullptr) {
                continue;
            }
            const std::string name = key.second + " in " + key.first;
            if (position.shares < 0) {
                add_once(check.left_out, name);
            } else if (!price_at(*prepared, key.second, week)) {
                const bool has_fallback =
                    nearest(prepared->implied, key.second, week, std::numeric_limits<int>::max()).has_value();
                add_once(has_fallback ? check.price_fallbacks : check.left_out, name);
            }
        }
    }
    return check;
}

std::expected<EstimateResult, std::string> build_estimates(const std::filesystem::path& data_dir, Date start) {
    auto prepared = prepare(data_dir, true);
    if (!prepared) {
        return std::unexpected(prepared.error());
    }
    const auto accounts = read_csv(data_dir / "accounts.csv");
    if (!accounts) {
        return std::unexpected(accounts.error());
    }

    EstimateResult result;
    result.transactions = prepared->transactions.size();
    result.notes = prepared->notes;
    Validation validation = validate(*prepared);
    result.mismatches = std::move(validation.mismatches);
    for (const std::string& late : validation.late_postings) {
        result.notes.push_back(late);
    }

    const std::filesystem::path folder = data_dir / "estimates";
    std::error_code error;
    std::filesystem::remove_all(folder, error);
    std::filesystem::create_directories(folder, error);
    if (error) {
        return std::unexpected(std::format("cannot create {}: {}", folder.string(), error.message()));
    }

    std::chrono::sys_days day = days(start);
    while (std::chrono::weekday{day} != std::chrono::Friday) {
        day += std::chrono::days{1};
    }
    const std::chrono::sys_days last_real = days(prepared->real_dates.back());
    for (; day <= last_real; day += std::chrono::days{7}) {
        const Date target{day};
        if (std::find(prepared->real_dates.begin(), prepared->real_dates.end(), target) !=
            prepared->real_dates.end()) {
            continue;
        }
        const auto portfolio = rebuild_week(*prepared, *accounts, target, result.notes);
        if (!portfolio) {
            return std::unexpected(portfolio.error());
        }
        std::ofstream file{folder / (format_date(target) + ".csv")};
        file << oop::to_holdings_csv(*portfolio);
        file.close();
        if (!file) {
            return std::unexpected(std::format("cannot write the estimate for {}", format_date(target)));
        }
        if (result.weeks == 0) {
            result.first = format_date(target);
        }
        result.last = format_date(target);
        ++result.weeks;
    }
    return result;
}

}
