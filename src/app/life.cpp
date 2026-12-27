#include "app/life.hpp"

#include "core/csv.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <map>
#include <string_view>
#include <system_error>
#include <utility>

namespace portfolio::app {

namespace {

constexpr int oldest_age = 120;
constexpr int default_end_age = 65;
constexpr std::string_view expense_prefix = "expense:";
constexpr std::string_view set_prefix = "set:";
constexpr std::string_view add_prefix = "add:";

enum class Unit { Age, Dollars, Percent, Switch };

struct Template {
    std::string_view name;
    std::vector<std::pair<std::string_view, std::string_view>> effects;
    bool starts_at_zero = false;
};

const std::vector<Template>& templates() {
    static const std::vector<Template> all = {
        {"Change jobs", {{"set:pay", "0"}, {"set:retirement", "0"}}},
        {"Have kids", {{"add:expense:Education / daycare", "0"}, {"add:expense:Groceries", "0"}, {"add:expense:Health", "0"}}},
        {"Buy a home",
         {{"asset_price", "0"},
          {"asset_growth", "3.00"},
          {"asset_down", "20.00"},
          {"asset_rate", "7.20"},
          {"set:expense:Rent / owning", "0"}}},
        {"Move", {{"set:expense:Rent / owning", "0"}}},
        {"Retire / FI", {{"from_age", "60"}, {"set:pay", "0"}, {"set:retirement", "0"}}, true},
        {"Social Security", {{"from_age", "67"}, {"add:pay", "24000"}}},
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
        if (item == "tax_drag" || item == "raise") {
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
        if (item == "one_off" || item == "asset_price") {
            return Unit::Dollars;
        }
        if (item == "asset_growth" || item == "asset_down" || item == "asset_rate") {
            return Unit::Percent;
        }
        if (item.starts_with(set_prefix) || item.starts_with(add_prefix)) {
            return target_unit(item.substr(set_prefix.size()));
        }
    }
    return std::nullopt;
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
    if (unit == Unit::Percent && std::abs(amount->cents) > 10'000) {
        return std::unexpected("a percentage has to be between -100 and 100");
    }
    return amount->cents;
}

std::expected<CsvTable, std::string> read_life(const std::filesystem::path& data_dir) {
    const std::vector<std::string> header = {"kind", "name", "item", "value"};
    const std::filesystem::path path = data_dir / "life.csv";
    if (!std::filesystem::exists(path)) {
        return CsvTable{header,
                        {{"base", "", "end_age", std::to_string(default_end_age)},
                         {"base", "", "growth", "7.00"},
                         {"base", "", "raise", "3.00"}}};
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

LifeStep walk(const Amounts& base, const std::vector<const Decision*>& chosen, int current, double start) {
    const auto rate = [&](const char* item) { return amount_of(base, item) / 10'000.0; };
    const auto money = [](double cents) { return Money{std::llround(cents)}; };
    const auto start_of = [&](const Decision& decision) { return std::max(decision.from_age.value_or(current), current); };

    LifeStep step;
    double net_worth = start;
    const int last = static_cast<int>(amount_of(base, "end_age"));
    for (int age = current; age <= last; ++age) {
        const int years = age - current;
        const double prices = grown(rate("raise"), years);
        Amounts now = base;
        double assets = 0.0;
        for (const std::string_view prefix : {set_prefix, add_prefix}) {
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
        double repaid = 0.0;
        for (const Decision* decision : chosen) {
            const int since = age - start_of(*decision);
            if (since < 0) {
                continue;
            }
            const double price = static_cast<double>(effect(*decision, "asset_price"));
            const double rise = effect(*decision, "asset_growth") / 10'000.0;
            const double paid = price * grown(rise, years - since);
            const double down = std::clamp(effect(*decision, "asset_down", 10'000) / 10'000.0, 0.0, 1.0);
            const Mortgage mortgage{paid * (1.0 - down), std::max(effect(*decision, "asset_rate") / 120'000.0, 0.0)};
            assets += price * grown(rise, years) - mortgage.owed(since);
            repaid += since < mortgage_years ? mortgage.payment() * 12.0 : 0.0;
            if (since == 0) {
                net_worth += effect(*decision, "one_off") * prices - paid * down;
            }
        }

        double invested = amount_of(now, "pay") + amount_of(now, "retirement");
        for (const auto& [item, value] : now) {
            invested -= item.starts_with(expense_prefix) ? value : 0.0;
        }
        invested -= repaid / prices;
        step.years.push_back(LifeYear{age, money(invested * prices), money(net_worth), money(assets), money(invested),
                                      money(net_worth / prices), money(assets / prices)});
        if (net_worth < 0.0 && !step.runs_out) {
            step.runs_out = age;
        }
        const double growth = amount_of(now, "growth") / 10'000.0 * (1.0 - rate("tax_drag"));
        net_worth = (net_worth > 0.0 ? net_worth * (1.0 + growth) : net_worth) + invested * prices;
    }
    return step;
}

bool sets_pay(const Decision& decision) {
    return std::any_of(decision.effects.begin(), decision.effects.end(),
                       [](const LifeValue& change) { return change.item == "set:pay"; });
}

std::optional<int> earliest_age(const Amounts& base, std::vector<const Decision*> path, std::size_t index, int current,
                                double start) {
    Decision moved = *path[index];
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

std::expected<Life, std::string> life(const std::filesystem::path& data_dir, Money todays_net_worth,
                                      std::optional<int> age_from_birth) {
    const auto table = read_life(data_dir);
    if (!table) {
        return std::unexpected(table.error());
    }
    Life result;
    Amounts base;
    for (const std::vector<std::string>& cells : table->rows) {
        const std::string& kind = cells[0];
        const std::string& name = cells[1];
        const std::string& item = cells[2];
        auto decision = std::find_if(result.decisions.begin(), result.decisions.end(),
                                     [&](const Decision& known) { return known.name == name; });
        if (kind == "decision" && decision == result.decisions.end()) {
            decision = result.decisions.insert(decision, Decision{name, false, {}, {}, {}, {}});
        }
        if (kind == "decision" && item.empty()) {
            continue;
        }
        const auto unit = unit_of(kind, item);
        if (!unit) {
            return std::unexpected(std::format("life.csv: '{}' is not something a {} can have", item, kind));
        }
        const auto value = parse_value(*unit, cells[3]);
        if (!value) {
            return std::unexpected(std::format("life.csv, {} {}: {}", name, item, value.error()));
        }
        if (kind == "base") {
            result.base.push_back(LifeValue{item, *value});
            base[item] = static_cast<double>(*value);
        } else if (item == "on") {
            decision->is_on = *value != 0;
        } else if (item == "from_age") {
            decision->from_age = static_cast<int>(*value);
        } else if (item == "until_age") {
            decision->until_age = static_cast<int>(*value);
        } else {
            decision->effects.push_back(LifeValue{item, *value});
        }
    }
    base.try_emplace("end_age", default_end_age);
    result.current_age = age_from_birth;
    if (base.contains("current_age")) {
        result.current_age = static_cast<int>(base["current_age"]);
    }
    if (!result.current_age) {
        return result;
    }
    const double start = base.contains("start") ? base["start"] : static_cast<double>(todays_net_worth.cents);
    std::vector<Decision*> ordered;
    for (Decision& decision : result.decisions) {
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
    for (std::size_t i = 0; i < ordered.size(); ++i) {
        if (sets_pay(*ordered[i])) {
            ordered[i]->earliest = earliest_age(base, chosen, i, *result.current_age, start);
        }
    }
    return result;
}

std::expected<void, std::string> set_life(const std::filesystem::path& data_dir, const std::string& kind,
                                          const std::string& name, const std::string& item, const std::string& value) {
    auto table = read_life(data_dir);
    if (!table) {
        return std::unexpected(table.error());
    }
    const auto unit = unit_of(kind, item);
    if (!unit || (kind == "base") != name.empty()) {
        return std::unexpected(std::format("'{}' is not something that can be set", item));
    }
    if (kind == "decision" && !has_decision(*table, name)) {
        return std::unexpected(std::format("there is no decision called '{}'", name));
    }
    const auto row = std::find_if(table->rows.begin(), table->rows.end(), [&](const std::vector<std::string>& cells) {
        return cells[0] == kind && cells[1] == name && cells[2] == item;
    });
    if (value.empty()) {
        if (row != table->rows.end()) {
            table->rows.erase(row);
        }
        return save_life(data_dir, *table);
    }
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
    std::map<std::string, std::string> now;
    for (const std::vector<std::string>& cells : table->rows) {
        if (cells[0] == "base") {
            now[std::string{set_prefix} + cells[2]] = cells[3];
        }
    }
    table->rows.push_back({"decision", name, "", ""});
    table->rows.push_back({"decision", name, "on", "1"});
    for (const auto& [item, value] : found->effects) {
        const auto current = now.find(std::string{item});
        const bool is_kept = found->starts_at_zero || current == now.end();
        table->rows.push_back({"decision", name, std::string{item}, is_kept ? std::string{value} : current->second});
    }
    return save_life(data_dir, *table);
}

std::expected<void, std::string> rename_decision(const std::filesystem::path& data_dir, const std::string& from,
                                                 const std::string& to) {
    auto table = read_life(data_dir);
    if (!table) {
        return std::unexpected(table.error());
    }
    if (to.empty() || has_decision(*table, to)) {
        return std::unexpected("that needs a name that is not already used");
    }
    for (std::vector<std::string>& cells : table->rows) {
        if (cells[0] == "decision" && cells[1] == from) {
            cells[1] = to;
        }
    }
    return save_life(data_dir, *table);
}

std::expected<void, std::string> delete_decision(const std::filesystem::path& data_dir, const std::string& name) {
    auto table = read_life(data_dir);
    if (!table) {
        return std::unexpected(table.error());
    }
    std::erase_if(table->rows, [&](const std::vector<std::string>& cells) {
        return cells[0] == "decision" && cells[1] == name;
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
