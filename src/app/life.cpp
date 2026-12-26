#include "app/life.hpp"

#include "core/csv.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <map>
#include <random>
#include <string_view>
#include <system_error>
#include <utility>

namespace portfolio::app {

namespace {

constexpr int oldest_age = 120;
constexpr int default_end_age = 90;
constexpr std::string_view expense_prefix = "expense:";
constexpr std::string_view set_prefix = "set:";
constexpr std::string_view add_prefix = "add:";
constexpr std::string_view decision_prefix = "decision:";

enum class Unit { Age, Dollars, Percent, Switch };

struct Template {
    std::string_view name;
    std::vector<std::pair<std::string_view, std::string_view>> effects;
};

const std::vector<Template>& templates() {
    static const std::vector<Template> all = {
        {"Career change", {{"set:pay", "0"}, {"set:retirement", "0"}}},
        {"Kids", {{"add:expense:Education / daycare", "0"}, {"add:expense:Groceries", "0"}, {"add:expense:Health", "0"}, {"add:leave", "0"}}},
        {"Buy a home", {{"asset_price", "0"}, {"asset_growth", "0"}, {"set:expense:Rent / owning", "0"}}},
        {"Move somewhere else", {{"set:expense:Rent / owning", "0"}}},
        {"Wedding or big purchase", {{"one_off", "0"}}},
        {"Inheritance or windfall", {{"one_off", "0"}}},
        {"Time off work", {{"set:pay", "0"}, {"set:retirement", "0"}}},
        {"Retire", {{"set:pay", "0"}, {"set:retirement", "0"}}},
        {"Invest more cautiously", {{"set:growth", "0"}, {"set:volatility", "0"}}},
        {"Something else", {}},
    };
    return all;
}

std::optional<Unit> target_unit(std::string_view target) {
    if (target == "growth" || target == "volatility") {
        return Unit::Percent;
    }
    if (target == "pay" || target == "retirement" || target == "leave" ||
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
        if (item == "tax_drag" || item == "pay_growth" || item == "inflation") {
            return Unit::Percent;
        }
        return item == "start" ? Unit::Dollars : target_unit(item);
    }
    if (kind == "decision") {
        if (item == "from_age" || item == "until_age") {
            return Unit::Age;
        }
        if (item == "one_off" || item == "asset_price") {
            return Unit::Dollars;
        }
        if (item == "asset_growth") {
            return Unit::Percent;
        }
        if (item.starts_with(set_prefix) || item.starts_with(add_prefix)) {
            return target_unit(item.substr(set_prefix.size()));
        }
    }
    if (kind == "path" && item.starts_with(decision_prefix)) {
        return Unit::Switch;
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
                         {"base", "", "volatility", "16.00"},
                         {"base", "", "pay_growth", "3.00"},
                         {"base", "", "inflation", "3.00"}}};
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

bool has_entry(const CsvTable& table, const std::string& kind, const std::string& name) {
    return std::any_of(table.rows.begin(), table.rows.end(), [&](const std::vector<std::string>& cells) {
        return cells[0] == kind && cells[1] == name;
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

std::int64_t effect(const Decision& decision, std::string_view item) {
    for (const LifeValue& value : decision.effects) {
        if (value.item == item) {
            return value.value;
        }
    }
    return 0;
}

struct Step {
    double lump = 0.0;
    double invested = 0.0;
    double growth = 0.0;
    double slower = 0.0;
    double volatility = 0.0;
    double prices = 1.0;
};

using Shocks = std::vector<std::vector<double>>;

Shocks market_shocks(std::size_t years) {
    constexpr double freedom = 5.0;
    const double scale = std::sqrt((freedom - 2.0) / freedom);
    std::mt19937_64 random{20'260'101};
    std::student_t_distribution<double> shock{freedom};
    Shocks shocks(market_runs, std::vector<double>(years));
    for (std::vector<double>& run : shocks) {
        for (double& year : run) {
            year = shock(random) * scale;
        }
    }
    return shocks;
}

double next_worth(double worth, double growth, const Step& step) {
    return (worth > 0.0 ? worth * (1.0 + growth) : worth) + step.invested;
}

int share(int count) {
    return static_cast<int>(std::llround(count * 10'000.0 / market_runs));
}

double market_growth(const Step& step, double shock) {
    return (1.0 + step.growth) * std::exp(step.volatility * shock) - 1.0;
}

double round_step(double rough) {
    const double power = std::pow(10.0, std::floor(std::log10(rough)));
    for (const double multiple : {1.0, 2.0, 2.5, 5.0}) {
        if (multiple * power >= rough) {
            return multiple * power;
        }
    }
    return 10.0 * power;
}

std::vector<EndingBin> bin_endings(std::vector<double> lasting, int failed, double prices) {
    std::vector<EndingBin> bins;
    if (failed > 0) {
        bins.push_back(EndingBin{{}, {}, share(failed), true});
    }
    if (lasting.empty()) {
        return bins;
    }
    for (double& ending : lasting) {
        ending /= prices;
    }
    std::sort(lasting.begin(), lasting.end());
    const double top = lasting[(lasting.size() - 1) * 95 / 100];
    const double width = round_step(std::max(top / 24.0, 100.0));
    const std::size_t count = static_cast<std::size_t>(top / width) + 1;
    std::vector<int> found(count, 0);
    for (const double ending : lasting) {
        ++found[std::min(static_cast<std::size_t>(ending / width), count - 1)];
    }
    for (std::size_t index = 0; index < count; ++index) {
        const Money from{std::llround(static_cast<double>(index) * width)};
        const Money to{index + 1 == count ? 0 : std::llround(static_cast<double>(index + 1) * width)};
        bins.push_back(EndingBin{from, to, share(found[index]), false});
    }
    return bins;
}

SampleRun retrace(std::string name, int first_age, const std::vector<Step>& steps, const std::vector<double>& shocks,
                  double start) {
    SampleRun run{std::move(name), {}, {}};
    double worth = start;
    double growth = 0.0;
    for (std::size_t year = 0; year < steps.size(); ++year) {
        const Step& step = steps[year];
        const int age = first_age + static_cast<int>(year);
        worth += step.lump;
        if (worth < 0.0 && !run.runs_out) {
            run.runs_out = age;
        }
        run.years.push_back(SampleYear{age, static_cast<int>(std::lround(growth * 10'000.0)),
                                       Money{std::llround(worth)}, Money{std::llround(worth / step.prices)}});
        growth = market_growth(step, shocks[year]);
        worth = next_worth(worth, growth, step);
    }
    return run;
}

void simulate(LifePath& path, const std::vector<Step>& steps, const Shocks& shocks, double start) {
    std::vector<double> worth(market_runs, start);
    std::vector<double> slower(market_runs, start);
    std::vector<char> has_failed(market_runs, false);
    std::vector<char> has_failed_slower(market_runs, false);
    std::vector<double> ordered;
    std::vector<double> endings;
    for (std::size_t year = 0; year < steps.size(); ++year) {
        const Step& step = steps[year];
        int lasting = 0;
        for (int run = 0; run < market_runs; ++run) {
            worth[run] += step.lump;
            slower[run] += step.lump;
            has_failed[run] = has_failed[run] || worth[run] < 0.0;
            has_failed_slower[run] = has_failed_slower[run] || slower[run] < 0.0;
            lasting += has_failed[run] ? 0 : 1;
        }
        endings = worth;
        ordered = worth;
        std::sort(ordered.begin(), ordered.end());
        const auto at = [&](int percent) { return ordered[static_cast<std::size_t>(market_runs) * percent / 100]; };
        const auto money = [](double cents) { return Money{std::llround(cents)}; };
        LifeYear& shown = path.years[year];
        shown.low = money(at(10));
        shown.middle = money(at(50));
        shown.high = money(at(90));
        shown.low_today = money(at(10) / step.prices);
        shown.middle_today = money(at(50) / step.prices);
        shown.high_today = money(at(90) / step.prices);
        shown.lasts = share(lasting);
        for (int run = 0; run < market_runs; ++run) {
            const double swing = std::exp(step.volatility * shocks[run][year]);
            worth[run] = next_worth(worth[run], market_growth(step, shocks[run][year]), step);
            slower[run] = next_worth(slower[run], (1.0 + step.slower) * swing - 1.0, step);
        }
    }
    path.lasts_if_slower =
        share(static_cast<int>(std::count(has_failed_slower.begin(), has_failed_slower.end(), false)));
    if (steps.empty()) {
        return;
    }

    std::vector<double> lasting;
    std::vector<int> ranked(market_runs);
    double total = 0.0;
    int leaving = 0;
    for (int run = 0; run < market_runs; ++run) {
        ranked[run] = run;
        if (!has_failed[run]) {
            lasting.push_back(endings[run]);
            total += endings[run];
            leaving += endings[run] + static_cast<double>(path.years.back().assets.cents) >=
                               static_cast<double>(path.goal.cents)
                           ? 1
                           : 0;
        }
    }
    const int failed = market_runs - static_cast<int>(lasting.size());
    path.leaves = share(leaving);
    path.endings = bin_endings(lasting, failed, 1.0);
    path.endings_today = bin_endings(lasting, failed, steps.back().prices);

    std::stable_sort(ranked.begin(), ranked.end(), [&](int a, int b) { return endings[a] < endings[b]; });
    const double average = total / market_runs;
    const int closest = *std::min_element(ranked.begin(), ranked.end(), [&](int a, int b) {
        return std::abs(endings[a] - average) < std::abs(endings[b] - average);
    });
    const std::pair<const char*, int> chosen[] = {
        {"Worst", ranked.front()}, {"Median", ranked[market_runs / 2]}, {"Average", closest}, {"Best", ranked.back()}};
    for (const auto& [name, run] : chosen) {
        path.samples.push_back(retrace(name, path.years.front().age, steps, shocks[run], start));
    }
}

LifePath walk(std::string name, const Amounts& base, const std::vector<const Decision*>& chosen, int current,
              double start, const Shocks& shocks) {
    const auto rate = [&](const char* item) { return amount_of(base, item) / 10'000.0; };
    const auto start_of = [&](const Decision& decision) { return std::max(decision.from_age.value_or(current), current); };
    std::vector<const Decision*> ordered = chosen;
    std::stable_sort(ordered.begin(), ordered.end(),
                     [&](const Decision* a, const Decision* b) { return start_of(*a) < start_of(*b); });

    LifePath path;
    path.name = std::move(name);
    for (const Decision* decision : chosen) {
        path.decisions.push_back(decision->name);
    }
    double net_worth = start;
    std::vector<Step> steps;
    const int last = static_cast<int>(amount_of(base, "end_age"));
    for (int age = current; age <= last; ++age) {
        const int years = age - current;
        const double prices = grown(rate("inflation"), years);
        const double wages = grown(rate("pay_growth"), years);
        Amounts now = base;
        double assets = 0.0;
        double lump = 0.0;
        for (const std::string_view prefix : {set_prefix, add_prefix}) {
            for (const Decision* decision : ordered) {
                if (age < start_of(*decision)) {
                    continue;
                }
                const bool has_ended = decision->until_age && age >= *decision->until_age;
                for (const LifeValue& change : decision->effects) {
                    const bool counts = !has_ended || change.item.substr(prefix.size()) == "leave";
                    if (counts && change.item.starts_with(prefix)) {
                        double& target = now[change.item.substr(prefix.size())];
                        target = prefix == set_prefix ? static_cast<double>(change.value) : target + change.value;
                    }
                }
            }
        }
        for (const Decision* decision : ordered) {
            if (age < start_of(*decision)) {
                continue;
            }
            const double price = effect(*decision, "asset_price") *
                                 grown(effect(*decision, "asset_growth") / 10'000.0, years);
            assets += price;
            if (age == start_of(*decision)) {
                lump += effect(*decision, "one_off") * prices - price;
            }
        }
        net_worth += lump;

        double expenses = 0.0;
        for (const auto& [item, value] : now) {
            expenses += item.starts_with(expense_prefix) ? value : 0.0;
        }
        const double invested =
            (amount_of(now, "pay") + amount_of(now, "retirement")) * wages - expenses * prices;
        const auto money = [](double cents) { return Money{std::llround(cents)}; };
        path.years.push_back(LifeYear{age, money(invested), money(net_worth), money(assets), money(invested / prices),
                                      money(net_worth / prices), money(assets / prices), {}, {}, {}, {}, {}, {}, 0});
        if (net_worth < 0.0 && !path.runs_out) {
            path.runs_out = age;
        }
        const double kept = 1.0 - rate("tax_drag");
        const double growth = amount_of(now, "growth") / 10'000.0;
        path.goal_today = money(amount_of(now, "leave"));
        path.goal = money(amount_of(now, "leave") * prices);
        steps.push_back(Step{lump, invested, growth * kept, (growth - 0.02) * kept,
                             std::max(amount_of(now, "volatility"), 0.0) / 10'000.0, prices});
        net_worth = next_worth(net_worth, growth * kept, steps.back());
    }
    simulate(path, steps, shocks, start);
    return path;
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
    std::vector<std::pair<std::string, std::vector<std::string>>> paths;
    for (const std::vector<std::string>& cells : table->rows) {
        const std::string& kind = cells[0];
        const std::string& name = cells[1];
        const std::string& item = cells[2];
        if (kind == "decision" && (result.decisions.empty() || result.decisions.back().name != name)) {
            const bool is_new = std::none_of(result.decisions.begin(), result.decisions.end(),
                                             [&](const Decision& decision) { return decision.name == name; });
            if (is_new) {
                result.decisions.push_back(Decision{name, {}, {}, {}});
            }
        }
        if (kind == "path" && std::none_of(paths.begin(), paths.end(), [&](const auto& path) { return path.first == name; })) {
            paths.push_back({name, {}});
        }
        if (item.empty() && kind != "base") {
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
        } else if (kind == "decision") {
            Decision& decision = *std::find_if(result.decisions.begin(), result.decisions.end(),
                                               [&](const Decision& d) { return d.name == name; });
            if (item == "from_age") {
                decision.from_age = static_cast<int>(*value);
            } else if (item == "until_age") {
                decision.until_age = static_cast<int>(*value);
            } else {
                decision.effects.push_back(LifeValue{item, *value});
            }
        } else {
            auto path = std::find_if(paths.begin(), paths.end(), [&](const auto& p) { return p.first == name; });
            path->second.push_back(item.substr(decision_prefix.size()));
        }
    }
    base.try_emplace("end_age", default_end_age);
    result.current_age = age_from_birth;
    if (!result.current_age && base.contains("current_age")) {
        result.current_age = static_cast<int>(base["current_age"]);
    }

    const double start = base.contains("start") ? base["start"] : static_cast<double>(todays_net_worth.cents);
    paths.insert(paths.begin(), {"As things are", {}});
    Shocks shocks;
    if (result.current_age) {
        shocks = market_shocks(static_cast<std::size_t>(std::max(base["end_age"] - *result.current_age + 1.0, 0.0)));
    }
    for (const auto& [name, decisions] : paths) {
        std::vector<const Decision*> chosen;
        for (const Decision& decision : result.decisions) {
            if (std::find(decisions.begin(), decisions.end(), decision.name) != decisions.end()) {
                chosen.push_back(&decision);
            }
        }
        if (result.current_age) {
            result.paths.push_back(walk(name, base, chosen, *result.current_age, start, shocks));
        } else {
            result.paths.push_back(LifePath{name, decisions, {}, 0, {}, {}, 0, {}, {}, {}, {}});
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
    const bool is_base = kind == "base";
    if ((kind != "decision" && kind != "path" && !is_base) || is_base != name.empty()) {
        return std::unexpected("that is not part of a life path");
    }
    if (item.empty()) {
        if (is_base || has_entry(*table, kind, name) || (kind == "path" && name == "As things are")) {
            return std::unexpected("that needs a name that is not already used");
        }
        table->rows.push_back({kind, name, "", ""});
        return save_life(data_dir, *table);
    }
    const auto unit = unit_of(kind, item);
    if (!unit) {
        return std::unexpected(std::format("'{}' is not something a {} can have", item, kind));
    }
    if (!is_base && !has_entry(*table, kind, name)) {
        return std::unexpected(std::format("there is no {} called '{}'", kind, name));
    }
    if (*unit == Unit::Switch && !value.empty() &&
        !has_entry(*table, "decision", item.substr(decision_prefix.size()))) {
        return std::unexpected("there is no such decision");
    }
    const auto row = std::find_if(table->rows.begin(), table->rows.end(), [&](const std::vector<std::string>& cells) {
        return cells[0] == kind && cells[1] == name && cells[2] == item;
    });
    if (value.empty()) {
        if (row != table->rows.end()) {
            table->rows.erase(row);
        }
        if (!is_base && !has_entry(*table, kind, name)) {
            table->rows.push_back({kind, name, "", ""});
        }
        return save_life(data_dir, *table);
    }
    const auto parsed = parse_value(*unit, value);
    if (!parsed) {
        return std::unexpected(parsed.error());
    }
    const std::string stored = *unit == Unit::Age      ? std::to_string(*parsed)
                               : *unit == Unit::Switch ? std::string{"1"}
                                                       : plain_money(Money{*parsed});
    if (row != table->rows.end()) {
        (*row)[3] = stored;
    } else {
        table->rows.push_back({kind, name, item, stored});
    }
    return save_life(data_dir, *table);
}

std::expected<void, std::string> rename_life(const std::filesystem::path& data_dir, const std::string& kind,
                                             const std::string& from, const std::string& to) {
    auto table = read_life(data_dir);
    if (!table) {
        return std::unexpected(table.error());
    }
    if (to.empty() || kind == "base" || has_entry(*table, kind, to) || (kind == "path" && to == "As things are")) {
        return std::unexpected("that needs a name that is not already used");
    }
    for (std::vector<std::string>& cells : table->rows) {
        if (cells[0] == kind && cells[1] == from) {
            cells[1] = to;
        }
        if (kind == "decision" && cells[0] == "path" && cells[2] == std::string{decision_prefix} + from) {
            cells[2] = std::string{decision_prefix} + to;
        }
    }
    return save_life(data_dir, *table);
}

std::expected<void, std::string> delete_life(const std::filesystem::path& data_dir, const std::string& kind,
                                             const std::string& name) {
    auto table = read_life(data_dir);
    if (!table) {
        return std::unexpected(table.error());
    }
    if (kind == "base") {
        return std::unexpected("the starting point cannot be deleted");
    }
    if (kind == "decision") {
        for (std::vector<std::string>& cells : table->rows) {
            if (cells[0] == "path" && cells[2] == std::string{decision_prefix} + name) {
                cells[2].clear();
                cells[3].clear();
            }
        }
    }
    std::erase_if(table->rows,
                  [&](const std::vector<std::string>& cells) { return cells[0] == kind && cells[1] == name; });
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
    if (name.empty() || has_entry(*table, "decision", name)) {
        return std::unexpected("that needs a name that is not already used");
    }
    table->rows.push_back({"decision", name, "", ""});
    for (const auto& [item, value] : found->effects) {
        std::string stored{value};
        if (item.starts_with(set_prefix) && template_name != "Retire" && template_name != "Time off work") {
            for (const std::vector<std::string>& cells : table->rows) {
                if (cells[0] == "base" && cells[2] == item.substr(set_prefix.size())) {
                    stored = cells[3];
                }
            }
        }
        table->rows.push_back({"decision", name, std::string{item}, stored});
    }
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
