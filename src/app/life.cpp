#include "app/life.hpp"

#include "core/csv.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <map>
#include <set>
#include <string_view>
#include <system_error>
#include <utility>

namespace portfolio::app {

namespace {

constexpr int oldest_age = 120;
constexpr std::int64_t default_raise = 300;
constexpr std::int64_t default_tax_drag = 2'000;
constexpr std::int64_t default_creep = 100;
constexpr std::int64_t default_withdraw_tax = 1'000;
constexpr std::string_view expense_prefix = "expense:";
constexpr std::string_view set_prefix = "set:";
constexpr std::string_view add_prefix = "add:";

enum class Unit { Age, Dollars, Percent, Switch };

struct Template {
    std::string_view name;
    std::vector<std::pair<std::string_view, std::string_view>> effects;
};

const std::vector<Template>& templates() {
    static const std::vector<Template> all = {
        {"Change jobs", {{"set:pay", ""}, {"set:retirement", ""}}},
        {"Have kids", {{"add:expense:Education / daycare", "0"}, {"add:expense:Groceries", "0"}, {"add:expense:Health", "0"}}},
        {"Buy a home",
         {{"asset_price", "0"},
          {"asset_growth", "3.00"},
          {"asset_down", "20.00"},
          {"asset_rate", "7.20"},
          {"set:expense:Rent / owning", ""}}},
        {"Move", {{"set:expense:Rent / owning", ""}}},
        {"Retire / FI", {{"from_age", "60"}, {"set:pay", "0"}, {"set:retirement", "0"}, {"spending", "90.00"}, {"health_until_65", "14000"}}},
        {"Social Security", {{"from_age", "67"}, {"add:pay", "24000"}}},
        {"Market crash", {{"market_drop", "30.00"}}},
        {"One-off cost or windfall", {{"one_off", "0"}}},
        {"Something else", {}},
    };
    return all;
}

std::optional<Unit> target_unit(std::string_view target) {
    if (target == "growth") {
        return Unit::Percent;
    }
    if (target == "pay" || target == "retirement" ||
        (target.starts_with(expense_prefix) && target.size() > expense_prefix.size())) {
        return Unit::Dollars;
    }
    return std::nullopt;
}

std::optional<Unit> unit_of(std::string_view kind, std::string_view item) {
    if (kind == "base") {
        if (item == "current_age" || item == "end_age") {
            return Unit::Age;
        }
        if (item == "tax_drag" || item == "raise" || item == "creep" || item == "withdraw_tax" || item == "crash") {
            return Unit::Percent;
        }
        return item == "start" ? Unit::Dollars : target_unit(item);
    }
    if (kind == "decision") {
        if (item == "on") {
            return Unit::Switch;
        }
        if (item == "from_age" || item == "until_age") {
            return Unit::Age;
        }
        if (item == "one_off" || item == "asset_price" || item == "health_until_65") {
            return Unit::Dollars;
        }
        if (item == "market_drop" || item == "spending" || item == "asset_growth" || item == "asset_down" || item == "asset_rate") {
            return Unit::Percent;
        }
        if (item.starts_with(set_prefix) || item.starts_with(add_prefix)) {
            return target_unit(item.substr(set_prefix.size()));
        }
    }
    return std::nullopt;
}

bool is_when(std::string_view item) {
    return item == "on" || item == "from_age" || item == "until_age";
}

std::string first_default(std::string_view item) {
    static const std::map<std::string_view, std::string_view> known = {
        {"asset_growth", "3.00"},       {"asset_down", "20.00"},     {"asset_rate", "7.20"},
        {"health_until_65", "14000.00"}, {"market_drop", "30.00"},     {"spending", "90.00"}};
    const auto found = known.find(item);
    return found != known.end() ? std::string{found->second} : item.starts_with(set_prefix) ? "" : "0";
}

std::expected<std::int64_t, std::string> parse_value(Unit unit, std::string text) {
    std::erase_if(text, [](char c) { return c == ' ' || c == '%'; });
    const auto amount = parse_money(text);
    if (!amount) {
        return std::unexpected(amount.error());
    }
    if (unit == Unit::Age) {
        if (amount->cents % 100 != 0 || amount->cents < 0 || amount->cents > oldest_age * 100) {
            return std::unexpected(std::format("an age has to be a whole number up to {}", oldest_age));
        }
        return amount->cents / 100;
    }
    if (unit == Unit::Percent && std::abs(amount->cents) > 20'000) {
        return std::unexpected("a percentage has to be between -200 and 200");
    }
    return amount->cents;
}

std::expected<CsvTable, std::string> read_life(const std::filesystem::path& data_dir) {
    const std::vector<std::string> header = {"kind", "name", "item", "value"};
    const std::filesystem::path path = data_dir / "life.csv";
    if (!std::filesystem::exists(path)) {
        return CsvTable{header, {}};
    }
    auto table = read_csv(path);
    if (table && table->header != header) {
        return std::unexpected("life.csv does not have the expected columns");
    }
    return table;
}

std::expected<void, std::string> save_life(const std::filesystem::path& data_dir, const CsvTable& table) {
    const std::filesystem::path pending = data_dir / "life.pending";
    if (const auto written = write_csv(pending, table); !written) {
        return written;
    }
    std::error_code error;
    std::filesystem::rename(pending, data_dir / "life.csv", error);
    if (error) {
        return std::unexpected(std::format("cannot save life.csv: {}", error.message()));
    }
    return {};
}

bool has_decision(const CsvTable& table, const std::string& name) {
    return std::any_of(table.rows.begin(), table.rows.end(), [&](const std::vector<std::string>& cells) {
        return cells[0] == "decision" && cells[1] == name;
    });
}

using Amounts = std::map<std::string, double>;

double amount_of(const Amounts& amounts, const std::string& name) {
    const auto found = amounts.find(name);
    return found == amounts.end() ? 0.0 : found->second;
}

double grown(double rate, int years) {
    return std::pow(1.0 + rate, years);
}

std::int64_t effect(const Decision& decision, std::string_view item, std::int64_t missing = 0) {
    for (const LifeValue& value : decision.effects) {
        if (value.item == item) {
            return value.value;
        }
    }
    return missing;
}

struct Mortgage {
    double borrowed = 0.0;
    double monthly_rate = 0.0;

    double payment() const {
        const int months = mortgage_years * 12;
        return monthly_rate == 0.0 ? borrowed / months : borrowed * monthly_rate / (1.0 - grown(monthly_rate, -months));
    }
    double owed(int years) const {
        const int months = std::min(years, mortgage_years) * 12;
        const double paid = monthly_rate == 0.0 ? payment() * months
                                                : payment() * (grown(monthly_rate, months) - 1.0) / monthly_rate;
        return std::max(borrowed * grown(monthly_rate, months) - paid, 0.0);
    }
};

struct Savings {
    double open = 0.0;
    double retirement = 0.0;

    double total() const { return open + retirement; }
    void cover(double lost) {
        if (open < 0.0 && retirement > 0.0) {
            const double taken = std::min(retirement, -open / (1.0 - lost));
            retirement -= taken;
            open += taken * (1.0 - lost);
        }
    }
};

LifeStep walk(const Amounts& base, const std::vector<const Decision*>& chosen, int current, Savings savings) {
    const auto rate = [&](const char* item) { return amount_of(base, item) / 10'000.0; };
    const auto money = [](double cents) { return Money{std::llround(cents)}; };
    const auto start_of = [&](const Decision& decision) { return std::max(decision.from_age.value_or(current), current); };

    LifeStep step;
    double lifestyle = 1.0;
    const int last = static_cast<int>(amount_of(base, "end_age"));
    for (int age = current; age <= last; ++age) {
        const int years = age - current;
        const double prices = grown(rate("raise"), years);
        Amounts now = base;
        for (auto& [item, value] : now) {
            value *= item.starts_with(expense_prefix) ? lifestyle : 1.0;
        }
        bool is_paid = false;
        double assets = 0.0;
        for (const std::string_view prefix : {set_prefix, add_prefix}) {
            is_paid = is_paid || (prefix == add_prefix && amount_of(now, "pay") > 0.0);
            for (const Decision* decision : chosen) {
                if (age < start_of(*decision) || (decision->until_age && age >= *decision->until_age)) {
                    continue;
                }
                for (const LifeValue& change : decision->effects) {
                    if (change.item.starts_with(prefix)) {
                        double& target = now[change.item.substr(prefix.size())];
                        target = prefix == set_prefix ? static_cast<double>(change.value) : target + change.value;
                    }
                }
            }
        }
        for (const Decision* decision : chosen) {
            const std::int64_t kept = effect(*decision, "spending", 10'000);
            if (kept == 10'000 || age < start_of(*decision) || (decision->until_age && age >= *decision->until_age)) {
                continue;
            }
            for (auto& [item, value] : now) {
                const bool is_own = std::any_of(decision->effects.begin(), decision->effects.end(), [&](const LifeValue& change) {
                    return change.item == std::string{set_prefix} + item || change.item == std::string{add_prefix} + item;
                });
                if (item.starts_with(expense_prefix) && !is_own) {
                    value *= std::max(kept / 10'000.0, 0.0);
                }
            }
        }
        double repaid = 0.0;
        double health = 0.0;
        double fallen = 1.0;
        double at_once = 0.0;
        for (const Decision* decision : chosen) {
            const int since = age - start_of(*decision);
            if (since < 0) {
                continue;
            }
            if (age < medicare_age && (!decision->until_age || age < *decision->until_age)) {
                health += static_cast<double>(effect(*decision, "health_until_65"));
            }
            const double price = static_cast<double>(effect(*decision, "asset_price"));
            const double rise = effect(*decision, "asset_growth") / 10'000.0;
            const double paid = price * grown(rise, years - since);
            const double down = std::clamp(effect(*decision, "asset_down", 10'000) / 10'000.0, 0.0, 1.0);
            const Mortgage mortgage{paid * (1.0 - down), std::max(effect(*decision, "asset_rate") / 120'000.0, 0.0)};
            assets += price * grown(rise, years) - mortgage.owed(since);
            repaid += since < mortgage_years ? mortgage.payment() * 12.0 : 0.0;
            if (since == 0) {
                at_once += effect(*decision, "one_off") * prices - paid * down;
                fallen *= 1.0 - std::clamp(effect(*decision, "market_drop") / 10'000.0, 0.0, 1.0);
            }
        }
        savings.open = (savings.open > 0.0 ? savings.open * fallen : savings.open) + at_once;
        savings.retirement *= fallen;
        savings.cover(std::clamp(rate("withdraw_tax"), 0.0, 0.8) + (age < penalty_age ? early_penalty : 0.0));
        const double net_worth = savings.total();

        const double contributed = amount_of(now, "retirement");
        double invested = amount_of(now, "pay") + contributed - health;
        for (const auto& [item, value] : now) {
            invested -= item.starts_with(expense_prefix) ? value : 0.0;
        }
        invested -= repaid / prices;
        step.years.push_back(LifeYear{age, money(invested * prices), money(net_worth), money(assets), money(invested),
                                      money(net_worth / prices), money(assets / prices)});
        if (money(net_worth) < Money{} && !step.runs_out) {
            step.runs_out = age;
        }
        const double growth = amount_of(now, "growth") / 10'000.0;
        savings.open = (savings.open > 0.0 ? savings.open * (1.0 + growth * (1.0 - rate("tax_drag"))) : savings.open) +
                       (invested - contributed) * prices;
        savings.retirement = savings.retirement * (1.0 + growth) + contributed * prices;
        lifestyle *= is_paid ? 1.0 + rate("creep") : 1.0;
    }
    return step;
}

bool sets_pay(const Decision& decision) {
    return std::any_of(decision.effects.begin(), decision.effects.end(),
                       [](const LifeValue& change) { return change.item == "set:pay"; });
}

std::optional<int> earliest_age(const Amounts& base, std::vector<const Decision*> path, std::size_t index, int current,
                                Savings start, double crash) {
    Decision moved = *path[index];
    moved.effects.push_back({.item = "market_drop", .value = std::llround(crash)});
    int first = current;
    int last = static_cast<int>(amount_of(base, "end_age"));
    for (std::size_t i = 0; i < path.size(); ++i) {
        const int age = std::max(path[i]->from_age.value_or(current), current);
        if (i < index && sets_pay(*path[i])) {
            first = std::max(first, age);
        } else if (i > index && sets_pay(*path[i])) {
            last = std::min(last, age);
        }
    }
    if (moved.until_age) {
        last = std::min(last, *moved.until_age - 1);
    }
    path[index] = &moved;
    for (int age = first; age <= last; ++age) {
        moved.from_age = age;
        if (!walk(base, path, current, start).runs_out) {
            return age;
        }
    }
    return std::nullopt;
}

}

namespace {

void put(std::vector<LifeValue>& values, const std::string& item, std::int64_t value, bool is_typed) {
    auto known = std::find_if(values.begin(), values.end(), [&](const LifeValue& entry) { return entry.item == item; });
    if (known == values.end()) {
        known = values.insert(known, {.item = item, .is_typed = false});
    }
    if (is_typed) {
        known->value = value;
        known->is_typed = true;
        return;
    }
    known->fallback = value;
    known->value = known->is_typed ? known->value : value;
}

}

std::expected<Life, std::string> life(const std::filesystem::path& data_dir, const Holdings& today,
                                      std::optional<int> age_from_birth) {
    const auto table = read_life(data_dir);
    if (!table) {
        return std::unexpected(table.error());
    }
    Life result;
    Amounts base;
    std::set<std::pair<std::string, std::string>> defaults;
    std::set<std::pair<std::string, std::string>> unchanged;
    for (const std::vector<std::string>& cells : table->rows) {
        const std::string& name = cells[1];
        const std::string& item = cells[2];
        const bool is_typed = cells[0] != "default";
        const std::string kind = is_typed ? cells[0] : name.empty() ? "base" : "decision";
        auto decision = std::find_if(result.decisions.begin(), result.decisions.end(),
                                     [&](const Decision& known) { return known.name == name; });
        if (kind == "decision" && decision == result.decisions.end()) {
            decision = result.decisions.insert(decision, Decision{.name = name});
        }
        if (kind == "decision" && item.empty()) {
            continue;
        }
        const auto unit = unit_of(kind, item);
        if (!unit) {
            return std::unexpected(std::format("life.csv: '{}' is not something a {} can have", item, kind));
        }
        const bool is_unchanged = !is_typed && cells[3].empty();
        const auto value = is_unchanged ? std::expected<std::int64_t, std::string>{0} : parse_value(*unit, cells[3]);
        if (!value) {
            return std::unexpected(std::format("life.csv, {} {}: {}", name, item, value.error()));
        }
        if (!is_typed) {
            defaults.emplace(name, item);
        }
        if (is_unchanged) {
            unchanged.emplace(name, item);
        }
        if (kind == "base") {
            put(result.base, item, *value, is_typed);
        } else if (item == "on") {
            decision->is_on = *value != 0;
        } else if (item == "from_age") {
            const int age = static_cast<int>(*value);
            (is_typed ? decision->from_age : decision->from_age_fallback) = age;
            decision->is_from_age_typed = decision->is_from_age_typed || is_typed;
        } else if (item == "until_age") {
            decision->until_age = static_cast<int>(*value);
        } else {
            put(decision->effects, item, *value, is_typed);
        }
    }
    const double stocks = std::clamp(today.stocks, 0.0, 1.0);
    result.mix_growth = std::llround((stocks * stock_growth + (1.0 - stocks) * other_growth) * 1'000.0) * 10;
    result.mix_crash = std::llround(stocks * stock_crash * 100.0) * 100;
    for (const auto& [item, value] : std::vector<std::pair<std::string, std::int64_t>>{
             {"end_age", long_life},
             {"growth", result.mix_growth},
             {"tax_drag", default_tax_drag},
             {"raise", default_raise},
             {"creep", default_creep},
             {"withdraw_tax", default_withdraw_tax},
             {"crash", result.mix_crash},
             {"pay", 0},
             {"retirement", today.contributed.cents}}) {
        const auto known = std::find_if(result.base.begin(), result.base.end(),
                                        [&](const LifeValue& entry) { return entry.item == item; });
        if (known == result.base.end() || known->is_typed) {
            put(result.base, item, known == result.base.end() || known->fallback == 0 ? value : known->fallback, false);
        }
    }
    for (const LifeValue& entry : result.base) {
        base[entry.item] = static_cast<double>(entry.value);
    }
    for (Decision& decision : result.decisions) {
        if (!decision.is_from_age_typed) {
            decision.from_age = decision.from_age_fallback;
        }
        for (LifeValue& change : decision.effects) {
            const bool has_default = defaults.contains({decision.name, change.item});
            if (!has_default || unchanged.contains({decision.name, change.item})) {
                const std::string first = first_default(change.item);
                const auto value = first.empty()
                                       ? std::llround(amount_of(base, change.item.substr(set_prefix.size())))
                                       : parse_value(Unit::Dollars, first).value_or(0);
                put(decision.effects, change.item, value, false);
            }
        }
    }
    result.current_age = age_from_birth;
    if (base.contains("current_age")) {
        result.current_age = static_cast<int>(base["current_age"]);
    }
    if (!result.current_age) {
        return result;
    }
    const double total = base.contains("start") ? base["start"] : static_cast<double>(today.net_worth.cents);
    const double part = today.net_worth.cents <= 0
                            ? 0.0
                            : std::clamp(static_cast<double>(today.retirement.cents) / today.net_worth.cents, 0.0, 1.0);
    const Savings start{total * (1.0 - part), total * part};
    std::vector<const Decision*> ordered;
    for (const Decision& decision : result.decisions) {
        if (decision.is_on) {
            ordered.push_back(&decision);
        }
    }
    std::stable_sort(ordered.begin(), ordered.end(), [](const Decision* a, const Decision* b) {
        return a->from_age.value_or(0) < b->from_age.value_or(0);
    });
    std::vector<const Decision*> chosen;
    result.steps.push_back(walk(base, chosen, *result.current_age, start));
    for (const Decision* decision : ordered) {
        chosen.push_back(decision);
        result.steps.push_back(walk(base, chosen, *result.current_age, start));
        result.steps.back().decision = decision->name;
    }
    Amounts whole_life = base;
    result.lasts_to = std::max(static_cast<int>(base["end_age"]), long_life);
    whole_life["end_age"] = result.lasts_to;
    for (Decision& decision : result.decisions) {
        if (!sets_pay(decision)) {
            continue;
        }
        std::vector<const Decision*> path = chosen;
        auto place = std::find(path.begin(), path.end(), &decision);
        if (place == path.end()) {
            place = std::find_if(path.begin(), path.end(), [&](const Decision* other) {
                return other->from_age.value_or(0) > decision.from_age.value_or(0);
            });
            place = path.insert(place, &decision);
        }
        const auto index = static_cast<std::size_t>(place - path.begin());
        decision.earliest = earliest_age(whole_life, path, index, *result.current_age, start, 0.0);
        decision.earliest_safe = earliest_age(whole_life, path, index, *result.current_age, start, base["crash"]);
    }
    return result;
}

std::expected<void, std::string> set_life(const std::filesystem::path& data_dir, const std::string& kind,
                                          const std::string& name, const std::string& item, const std::string& value) {
    auto table = read_life(data_dir);
    if (!table) {
        return std::unexpected(table.error());
    }
    const bool is_default = kind == "default";
    const std::string owner = is_default ? (name.empty() ? "base" : "decision") : kind;
    const auto unit = unit_of(owner, item);
    if (!unit || (owner == "base") != name.empty()) {
        return std::unexpected(std::format("'{}' is not something that can be set", item));
    }
    if (owner == "decision" && !has_decision(*table, name)) {
        return std::unexpected(std::format("there is no decision called '{}'", name));
    }
    const auto find = [&](const std::string& wanted) {
        return std::find_if(table->rows.begin(), table->rows.end(), [&](const std::vector<std::string>& cells) {
            return cells[0] == wanted && cells[1] == name && cells[2] == item;
        });
    };
    if (value.empty()) {
        const bool has_line = owner == "base" ? item.starts_with(expense_prefix) : !is_when(item);
        const auto typed = find(owner);
        if (!is_default && has_line && find("default") == table->rows.end()) {
            const std::vector<std::string> fallback = {"default", name, item, first_default(item)};
            if (typed != table->rows.end()) {
                *typed = fallback;
            } else {
                table->rows.push_back(fallback);
            }
        } else if (typed != table->rows.end()) {
            table->rows.erase(typed);
        }
        if (const auto fallback = find("default"); is_default && fallback != table->rows.end()) {
            table->rows.erase(fallback);
        }
        return save_life(data_dir, *table);
    }
    const auto row = find(kind);
    const auto parsed = parse_value(*unit, value);
    if (!parsed) {
        return std::unexpected(parsed.error());
    }
    const std::string stored = *unit == Unit::Age      ? std::to_string(*parsed)
                               : *unit == Unit::Switch ? std::string{*parsed != 0 ? "1" : "0"}
                                                       : plain_money(Money{*parsed});
    if (row != table->rows.end()) {
        (*row)[3] = stored;
    } else {
        table->rows.push_back({kind, name, item, stored});
    }
    return save_life(data_dir, *table);
}

std::vector<std::string> decision_templates() {
    std::vector<std::string> names;
    for (const Template& entry : templates()) {
        names.emplace_back(entry.name);
    }
    return names;
}

std::expected<void, std::string> add_decision(const std::filesystem::path& data_dir, const std::string& template_name,
                                              const std::string& name) {
    const auto found = std::find_if(templates().begin(), templates().end(),
                                    [&](const Template& entry) { return entry.name == template_name; });
    if (found == templates().end()) {
        return std::unexpected("there is no such kind of decision");
    }
    auto table = read_life(data_dir);
    if (!table) {
        return std::unexpected(table.error());
    }
    if (name.empty() || has_decision(*table, name)) {
        return std::unexpected("that needs a name that is not already used");
    }
    table->rows.push_back({"decision", name, "", ""});
    table->rows.push_back({"decision", name, "on", "1"});
    for (const auto& [item, value] : found->effects) {
        table->rows.push_back({"default", name, std::string{item}, std::string{value}});
    }
    return save_life(data_dir, *table);
}

std::expected<void, std::string> rename_decision(const std::filesystem::path& data_dir, const std::string& from,
                                                 const std::string& to) {
    auto table = read_life(data_dir);
    if (!table) {
        return std::unexpected(table.error());
    }
    if (from.empty() || to.empty() || has_decision(*table, to)) {
        return std::unexpected("that needs a name that is not already used");
    }
    for (std::vector<std::string>& cells : table->rows) {
        if (cells[1] == from) {
            cells[1] = to;
        }
    }
    return save_life(data_dir, *table);
}

std::expected<void, std::string> delete_decision(const std::filesystem::path& data_dir, const std::string& name) {
    if (name.empty()) {
        return std::unexpected("there is no decision without a name");
    }
    auto table = read_life(data_dir);
    if (!table) {
        return std::unexpected(table.error());
    }
    std::erase_if(table->rows, [&](const std::vector<std::string>& cells) {
        return cells[1] == name;
    });
    return save_life(data_dir, *table);
}

std::expected<std::optional<Date>, std::string> birth_date(const std::filesystem::path& data_dir) {
    const std::filesystem::path path = data_dir / "profile.csv";
    if (!std::filesystem::exists(path)) {
        return std::nullopt;
    }
    const auto table = read_csv(path);
    if (!table) {
        return std::unexpected(table.error());
    }
    for (const std::vector<std::string>& cells : table->rows) {
        if (cells.size() == 2 && cells[0] == "birth_date") {
            const auto date = parse_date(cells[1]);
            if (!date) {
                return std::unexpected("profile.csv: " + date.error());
            }
            return *date;
        }
    }
    return std::nullopt;
}

std::expected<void, std::string> set_birth_date(const std::filesystem::path& data_dir, std::optional<Date> date) {
    CsvTable table{{"item", "value"}, {}};
    if (date) {
        table.rows.push_back({"birth_date", format_date(*date)});
    }
    return write_csv(data_dir / "profile.csv", table);
}

int age_on(Date birth, Date day) {
    const int years = static_cast<int>(day.year()) - static_cast<int>(birth.year());
    const bool is_before_birthday = std::pair{day.month(), day.day()} < std::pair{birth.month(), birth.day()};
    return years - (is_before_birthday ? 1 : 0);
}

}
