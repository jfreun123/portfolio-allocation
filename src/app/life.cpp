#include "app/life.hpp"

#include "app/benefits.hpp"
#include "app/checks.hpp"
#include "app/recheck.hpp"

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
constexpr std::int64_t most_dollars = 1'000'000'000;
constexpr std::int64_t default_raise = 300;
constexpr std::int64_t default_tax_drag = 2'000;
constexpr std::int64_t default_creep = 100;
constexpr std::int64_t default_withdraw_tax = 1'000;
constexpr double second_adult = 1.5;
constexpr std::int64_t groceries_for_two = 880'000;
constexpr double same_stage = 0.03;
constexpr std::string_view expense_prefix = "expense:";
constexpr std::string_view set_prefix = "set:";
constexpr std::string_view add_prefix = "add:";
constexpr std::string_view until_decision = "until_decision";

enum class Unit { Age, Dollars, Percent, Switch };

struct Template {
    std::string_view name;
    std::string_view about;
    std::vector<std::pair<std::string_view, std::string_view>> effects;
    bool is_at_least_now = false;
    bool is_offered = true;
};

const std::vector<Template>& templates() {
    static const std::vector<Template> all = {
        {"Change jobs", "", {{"set:pay", ""}, {"set:retirement", ""}}},
        {"Become a teacher",
         "A New York City teacher's first-year pay with a master's. It rises with experience. Payments into the pension, "
         "and the pension itself, are not counted.",
         {{"comp", "80166"}, {"set:pay", ""}, {"set:retirement", "0"}}},
        {"Retire / FI",
         "Housing is about what a nice Brooklyn two-bedroom rents for. Vacation is a guess at traveling a lot: people over 50 "
         "plan on about $7,300 a year. People tend to spend a little less on the rest once they stop working. Health insurance is a mid-priced New York plan "
         "with no employer paying. Growth is what 60% in stocks and 40% in bonds and cash might earn, which swings less "
         "once you live on it.",
         {{"from_age", "60"}, {"set:pay", "0"}, {"set:retirement", "0"}, {"set:growth", "6.10"},
          {"set:expense:Rent / owning", "66000"}, {"set:expense:Vacation", "24000"}, {"spending", ""}, {"health_until_65", ""}, {"leave", "0"}}},
        {"Pay more rent",
         "The middle rent on a new Brooklyn lease in late 2026, all sizes together. If you already pay more, it starts "
         "from what you pay. It lasts until another decision changes your rent, such as kids or buying a home.",
         {{"set:expense:Rent / owning", "47400"}},
         true},
        {"Buy a home",
         "About the middle price of a Brooklyn condo, with 20% down. Taxes and fees follow the price, at 2% of it "
         "a year.",
         {{"asset_price", ""}, {"asset_growth", ""}, {"asset_down", ""}, {"asset_rate", ""}, {"set:expense:Rent / owning", ""}}},
        {"Get married",
         "Your partner's pay is about the average for a private job in New York City. Their 401(k) uses the same "
         "percentages as yours, under Fine details. The budget is for the two of you: half again what you "
         "spend now on everything but housing, which is how the OECD counts a second adult. Groceries "
         "are at least what the USDA's moderate plan costs two adults, about $730 a month. If you already spend for two, "
         "type your own amounts. What they bring starts at $0, since only you would know.",
         {{"from_age", "32"}, {"partner_comp", ""}, {"partner_until", ""}, {"partner_savings", ""}}},
        {"Partner changes jobs",
         "Starts from what they earned just before. Use it for a raise, a new job, or going back to work after a break. It lasts "
         "until their next change, or the age they stop.",
         {{"partner_pay", ""}, {"partner_until", ""}}},
        {"Have kids",
         "For two kids in Brooklyn: a three-bedroom rental, a moderate food budget and a family health plan. "
         "The kids are two years apart. Daycare is what a Brooklyn center charges, and public pre-K starts at 4. "
         "After-school and camps is a rough guess: half that, or less, with city programs. The School and "
         "College menus fill in a yearly cost for each kid, before any aid. Tutoring is two hours a week at $75. "
         "Religious is the average for Catholic schools in New York. Private is a well-known Brooklyn or Manhattan "
         "school. College is the national average with housing and food. "
         "Everything else is their clothes, sports, lessons, toys and haircuts, on top of your own. It is what "
         "higher-income families in the urban Northeast spend, from the USDA, at today's prices. A car is not "
         "counted. Any other cost you already spend more on stays as it is.",
         {{"from_age", "32"},
          {"set:expense:Rent / owning", "80400"},
          {"set:expense:Utilities", "3600"},
          {"set:expense:Groceries", "16800"},
          {"set:expense:Vacation", "9600"},
          {"set:expense:Health", "10800"},
          {"set:expense:Cleaning", "3600"},
          {"set:expense:Everything else", "+9600"},
          {"kids_daycare", ""},
          {"kids_tuition", ""},
          {"kids_school", ""},
          {"kids_college", ""}},
         true},
        {"One-time money",
         "Money in or out once: a wedding, a car, an inheritance, or a gift to your kids. The amount is only a placeholder. "
         "For money you get, type what you would have left after any tax. Large gifts can mean filing a gift tax form, but "
         "you usually owe nothing.",
         {{"one_off", "-25000"}}},
        {"Social Security",
         "Worked out from the pay in your plan, by the 2026 formula: your best 35 years, from now until you claim. Years you "
         "have already worked are not counted, so it may be a little low. A partner is counted as if they had their pay "
         "from now on, and gets at least half of yours. The cut comes from the 2026 trustees' report: enough to pay 78% "
         "from late 2032, falling to 62% by 2100. For someone claiming in the 2060s that averages about a third. Tax on it "
         "is not counted.",
         {{"from_age", "67"}, {"add:pay", ""}, {"partner_benefit", ""}, {"benefit_cut", ""}}},
        {"Something else", "", {}},
        {"Invest more cautiously", "What 60% in stocks and 40% in bonds and cash might grow.", {{"set:growth", "6.10"}}, false, false},
        {"Market crash", "", {{"market_drop", ""}}, false, false},
        {"Receive a lump sum",
         "Money you get once: a gift, an inheritance, marrying into money or selling something. The amount is only a "
         "placeholder. Type what you would have left after any tax.",
         {{"one_off", "100000"}}, false, false},
        {"Pay a one-time cost",
         "Money you spend once, such as a wedding or a car. The amount is only a placeholder.",
         {{"one_off", "-25000"}}, false, false},
        {"Give my kids money",
         "Money you hand over while you are alive, such as for a home or a wedding. The amount is only a placeholder. "
         "You usually owe no tax on it, but above a yearly limit for each child you have to file a gift tax form.",
         {{"from_age", "60"}, {"one_off", "-200000"}}, false, false},
    };
    return all;
}

const Template* find_template(std::string_view name) {
    const auto found = std::find_if(templates().begin(), templates().end(),
                                    [&](const Template& entry) { return entry.name == name; });
    return found == templates().end() ? nullptr : &*found;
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
        if (item == "tax_drag" || item == "raise" || item == "creep" || item == "withdraw_tax" || item == "crash" || item == "own_401k" || item == "match_401k") {
            return Unit::Percent;
        }
        if (item == "married") {
            return Unit::Switch;
        }
        return item == "start" || item == "comp" ? Unit::Dollars : target_unit(item);
    }
    if (kind == "decision") {
        if (item == "on") {
            return Unit::Switch;
        }
        if (item == "from_age" || item == "until_age" || item == "for_years" || item == "partner_until") {
            return Unit::Age;
        }
        if (item == "comp" || item == "one_off" || item == "asset_price" || item == "asset_help" || item == "health_until_65" || item == "leave" ||
            item == "partner_comp" || item == "partner_pay" || item == "partner_savings" || item == "partner_costs" || item == "partner_benefit" || item.starts_with("kids_")) {
            return Unit::Dollars;
        }
        if (item == "benefit_cut" || item == "market_drop" || item == "spending" || item == "asset_growth" || item == "asset_down" || item == "asset_rate") {
            return Unit::Percent;
        }
        if (item.starts_with(set_prefix) || item.starts_with(add_prefix)) {
            return target_unit(item.substr(set_prefix.size()));
        }
    }
    return std::nullopt;
}

bool ends(std::string_view item) {
    return item == "until_age" || item == "for_years" || item == until_decision;
}

bool is_when(std::string_view item) {
    return item == "on" || item == "from_age" || ends(item);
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

std::expected<void, std::string> allowed(std::string_view item, Unit unit, std::int64_t value) {
    struct Range {
        std::string_view item;
        int low;
        int high;
    };
    static constexpr Range ranges[] = {
        {"growth", -20, 30},   {"raise", -5, 20},      {"creep", -5, 20},      {"tax_drag", 0, 100},   {"withdraw_tax", 0, 80},
        {"crash", 0, 100},     {"own_401k", 0, 100},   {"match_401k", 0, 100}, {"spending", 0, 200},   {"market_drop", 0, 100},
        {"asset_down", 0, 100}, {"benefit_cut", 0, 100}, {"asset_rate", 0, 30}, {"asset_growth", -20, 30}};
    const std::string_view target = item.starts_with(set_prefix) ? item.substr(set_prefix.size()) : item;
    if (unit == Unit::Percent) {
        for (const Range& range : ranges) {
            if (range.item == target && (value < range.low * 100 || value > range.high * 100)) {
                return std::unexpected(std::format("that has to be between {}% and {}%", range.low, range.high));
            }
        }
    }
    if (unit == Unit::Dollars) {
        const bool may_be_negative = item == "one_off" || item == "partner_savings" || item == "start" || item.starts_with(add_prefix);
        if (value < 0 && !may_be_negative) {
            return std::unexpected("that can't be below $0");
        }
        if (std::abs(value) > most_dollars * 100) {
            return std::unexpected("that is over $1 billion, so it looks like a typo");
        }
    }
    return {};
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

std::int64_t usual_value(const Decision& decision, const Template* kind, const Amounts& base, const std::string& item, int years) {
    static const std::map<std::string_view, std::int64_t> known = {
        {"asset_price", 120'000'000}, {"asset_help", 10'000'000}, {"asset_down", 2'000}, {"asset_rate", 720},
        {"health_until_65", 1'400'000}, {"kids_daycare", 2'760'000}, {"partner_comp", 7'800'000}, {"partner_pay", 7'800'000}, {"partner_until", 65}, {"partner_benefit", 0}, {"partner_savings", 0}, {"benefit_cut", 3'300}, {"kids_tuition", 0}, {"kids_school", 800'000}, {"kids_college", 3'100'000}, {"market_drop", 3'000}, {"spending", 9'000}};
    const bool is_set = item.starts_with(set_prefix);
    const std::int64_t now = is_set ? std::llround(amount_of(base, item.substr(set_prefix.size()))) : 0;
    if (kind != nullptr) {
        for (const auto& [name, value] : kind->effects) {
            if (name == item && value.starts_with('+')) {
                return now + parse_value(Unit::Dollars, std::string{value.substr(1)}).value_or(0);
            }
            if (name == item && !value.empty()) {
                const std::int64_t usual = parse_value(Unit::Dollars, std::string{value}).value_or(0);
                if (item == "set:growth") {
                    return std::min(usual, now);
                }
                return kind->is_at_least_now ? std::max(usual, now) : usual;
            }
        }
    }
    if (const std::int64_t price = effect(decision, "asset_price"); price > 0 && item == "set:expense:Rent / owning") {
        return price / 50;
    }
    if (item == "add:pay") {
        return 0;
    }
    if (item == "asset_growth") {
        return std::llround(amount_of(base, "raise"));
    }
    if (decision.kind == "Get married" && item.starts_with("set:expense:")) {
        const std::int64_t shared = std::llround(now * (item == "set:expense:Rent / owning" ? 1.0 : second_adult) * grown(amount_of(base, "creep") / 10'000.0, std::max(years, 0)));
        return item == "set:expense:Groceries" ? std::max(shared, groceries_for_two) : shared;
    }
    if (decision.kind == "Retire / FI" && item.starts_with("set:expense:")) {
        return std::llround(now * grown(amount_of(base, "creep") / 10'000.0, std::max(years, 0)));
    }
    const auto found = known.find(item);
    return found == known.end() ? now : found->second;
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

int start_age(const Decision& decision, int current) {
    return std::max(decision.from_age.value_or(current), current);
}

const Decision* next_job(const Decision& decision, const std::vector<const Decision*>& path) {
    const auto place = std::find_if(path.begin(), path.end(), [&](const Decision* other) { return other->name == decision.name; });
    if (place == path.end()) {
        return nullptr;
    }
    const auto next = std::find_if(place + 1, path.end(), [](const Decision* other) { return other->is_job; });
    return next == path.end() ? nullptr : *next;
}

std::optional<int> end_age(const Decision& decision, const std::vector<const Decision*>& path, int current) {
    if (decision.is_job) {
        const Decision* next = next_job(decision, path);
        return next == nullptr ? std::nullopt : std::optional<int>{start_age(*next, current)};
    }
    if (!decision.until_decision.empty()) {
        for (const Decision* other : path) {
            if (other->name == decision.until_decision && other->name != decision.name) {
                return start_age(*other, current);
            }
        }
        return std::nullopt;
    }
    return decision.until_age;
}

constexpr std::string_view set_rent = "set:expense:Rent / owning";

bool has_item(const Decision& decision, std::string_view item) {
    return std::any_of(decision.effects.begin(), decision.effects.end(), [&](const LifeValue& change) { return change.item == item; });
}

bool waits_for_kids(const Decision& decision, std::string_view item) {
    return (decision.kind == "Retire / FI" || decision.kind == "Get married") && item.starts_with("set:expense:");
}

bool owns_home(const Decision& decision) { return effect(decision, "asset_price") > 0; }

bool sets_pay(const Decision& decision) {
    return std::any_of(decision.effects.begin(), decision.effects.end(),
                       [](const LifeValue& change) { return change.item == "set:pay"; });
}

bool is_job_kind(const std::string& kind) {
    return find_template(kind) == nullptr || kind == "Change jobs" || kind == "Become a teacher" || kind == "Retire / FI";
}

bool has_partner(const Decision& decision) {
    return std::any_of(decision.effects.begin(), decision.effects.end(),
                       [](const LifeValue& change) { return change.item == "partner_comp"; });
}

PayRules rules_of(const Amounts& base) {
    return {amount_of(base, "married") != 0.0, std::max(amount_of(base, "own_401k"), 0.0) / 10'000.0,
            std::max(amount_of(base, "match_401k"), 0.0) / 10'000.0};
}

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

Money own_total(const Amounts& base, const std::vector<const Decision*>& path, int age, int current) {
    Money own = Money{std::llround(amount_of(base, "comp"))};
    for (const Decision* decision : path) {
        const std::optional<int> end = end_age(*decision, path, current);
        if (sets_pay(*decision) && age >= start_age(*decision, current) && (!end || age < *end)) {
            own = decision->pay ? decision->pay->check.total : Money{};
        }
    }
    return own;
}

Money partner_total(const std::vector<const Decision*>& path, const Decision& marriage, int age, int current) {
    const Decision* job = &marriage;
    for (const Decision* decision : path) {
        const int start = start_age(*decision, current);
        if (has_item(*decision, "partner_pay") && start <= age && start >= start_age(*job, current)) {
            job = decision;
        }
    }
    const std::string_view pay = job == &marriage ? "partner_comp" : "partner_pay";
    return Money{age < effect(*job, "partner_until", long_life) ? effect(*job, pay) : 0};
}

Partner partner_at(const Amounts& base, const std::vector<const Decision*>& path, const Decision& marriage, int age, int current) {
    return partner_adds(own_total(base, path, age, current), partner_total(path, marriage, age, current), rules_of(base));
}

const Decision* marriage_at(const std::vector<const Decision*>& path, int age, int current) {
    for (const Decision* decision : path) {
        const std::optional<int> end = end_age(*decision, path, current);
        if (has_partner(*decision) && age >= start_age(*decision, current) && (!end || age < *end)) {
            return decision;
        }
    }
    return nullptr;
}

void work_out_benefits(Decision& decision, const Amounts& base, const std::vector<const Decision*>& path, int current) {
    const int claimed = start_age(decision, current);
    const Decision* marriage = marriage_at(path, claimed, current);
    std::vector<Money> mine;
    std::vector<Money> theirs;
    for (int age = current; age < claimed; ++age) {
        mine.push_back(own_total(base, path, age, current));
        theirs.push_back(marriage == nullptr ? Money{} : partner_total(path, *marriage, age, current));
    }
    const auto own = static_cast<double>(yearly_benefit(mine).cents);
    const auto partner = static_cast<double>(yearly_benefit(theirs).cents);
    const double kept = claim_factor(claimed) * (1.0 - std::clamp(effect(decision, "benefit_cut") / 10'000.0, 0.0, 1.0));
    const auto settle = [&](const std::string& item, double amount) {
        if (has_item(decision, item)) {
            put(decision.effects, item, std::llround(amount * kept), false);
        }
    };
    settle("add:pay", marriage == nullptr ? own : std::max(own, partner / 2.0));
    settle("partner_benefit", marriage == nullptr ? 0.0 : std::max(partner, own / 2.0));
}

bool is_social_security(const Decision& decision) {
    return decision.kind == "Social Security";
}

double kids_cost(const Decision& decision, int kid_age, std::string_view item) {
    const bool is_school = item == "kids_school" || item == "kids_tuition";
    const int from = item == "kids_daycare" ? 0 : is_school ? school_from : college_from;
    const int until = item == "kids_daycare" ? school_from : is_school ? college_from : college_from + college_years;
    return kid_age >= from && kid_age < until ? static_cast<double>(effect(decision, item)) : 0.0;
}

double kids_cost(const Decision& decision, int kid_age) {
    double total = 0.0;
    for (const char* item : {"kids_daycare", "kids_tuition", "kids_school", "kids_college"}) {
        total += kids_cost(decision, kid_age, item);
    }
    return total;
}

LifeStep walk_as_given(const Amounts& base, const std::vector<const Decision*>& chosen, int current, Savings savings,
                       bool keeps_budget) {
    const auto rate = [&](const char* item) { return amount_of(base, item) / 10'000.0; };
    const auto money = [](double cents) { return Money{std::llround(cents)}; };
    const auto start_of = [&](const Decision& decision) { return start_age(decision, current); };
    const auto is_over = [&](const Decision& decision, int age) {
        const std::optional<int> end = end_age(decision, chosen, current);
        return end && age >= *end;
    };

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
        std::map<std::string, std::string> sources;
        std::vector<BudgetLine> income;
        const auto receive = [&](const std::string& item, double amount, const std::string& source) {
            if (keeps_budget && std::abs(amount) >= 0.5) {
                income.push_back(BudgetLine{item, money(amount), source});
            }
        };
        double assets = 0.0;
        const bool is_owner = std::any_of(chosen.begin(), chosen.end(), [&](const Decision* decision) {
            return owns_home(*decision) && age >= start_of(*decision) && !is_over(*decision, age);
        });
        for (const std::string_view prefix : {set_prefix, add_prefix}) {
            is_paid = is_paid || (prefix == add_prefix && amount_of(now, "pay") > 0.0);
            if (prefix == add_prefix) {
                receive("pay", amount_of(now, "pay"), sources["pay"]);
            }
            for (const Decision* decision : chosen) {
                if (age < start_of(*decision) || is_over(*decision, age)) {
                    continue;
                }
                for (const LifeValue& change : decision->effects) {
                    if (is_owner && change.item == set_rent && !owns_home(*decision)) {
                        continue;
                    }
                    if (waits_for_kids(*decision, change.item) && std::any_of(chosen.begin(), chosen.end(), [&](const Decision* other) {
                            return other->kind == "Have kids" && has_item(*other, change.item) && age >= start_of(*other) && !is_over(*other, age);
                        })) {
                        continue;
                    }
                    if (change.item.starts_with(prefix)) {
                        double& target = now[change.item.substr(prefix.size())];
                        target = prefix == set_prefix ? static_cast<double>(change.value) : target + change.value;
                        if (change.item == "add:pay") {
                            receive(is_social_security(*decision) ? "benefit" : "extra", static_cast<double>(change.value), decision->name);
                        }
                        if (keeps_budget) {
                            std::string& source = sources.try_emplace(change.item.substr(prefix.size()), "").first->second;
                            source = prefix == set_prefix ? decision->name : (source.empty() ? "" : source + " + ") + decision->name;
                        }
                    }
                }
            }
        }
        double partner_pay = 0.0;
        for (const Decision* decision : chosen) {
            if (has_partner(*decision) && age >= start_of(*decision) && !is_over(*decision, age)) {
                const Partner partner = partner_at(base, chosen, *decision, age, current);
                now["pay"] += static_cast<double>(partner.take_home.cents);
                partner_pay += static_cast<double>(partner.take_home.cents - partner.tax_saved.cents);
                now["retirement"] += static_cast<double>(partner.saved.cents);
                receive("partner_pay", static_cast<double>(partner.take_home.cents - partner.tax_saved.cents), decision->name);
                receive("tax_saved", static_cast<double>(partner.tax_saved.cents), decision->name);
            }
        }
        for (const Decision* decision : chosen) {
            if (age >= start_of(*decision) && !is_over(*decision, age) && marriage_at(chosen, age, current) != nullptr) {
                now["pay"] += static_cast<double>(effect(*decision, "partner_benefit"));
                partner_pay += static_cast<double>(effect(*decision, "partner_benefit"));
                receive("partner_benefit", static_cast<double>(effect(*decision, "partner_benefit")), decision->name);
            }
        }
        for (const Decision* decision : chosen) {
            const std::int64_t kept = effect(*decision, "spending", 10'000);
            if (kept == 10'000 || age < start_of(*decision) || is_over(*decision, age)) {
                continue;
            }
            for (auto& [item, value] : now) {
                const bool is_own = std::any_of(decision->effects.begin(), decision->effects.end(), [&](const LifeValue& change) {
                    return change.item == std::string{set_prefix} + item || change.item == std::string{add_prefix} + item;
                });
                if (item.starts_with(expense_prefix) && !is_own) {
                    value *= std::max(kept / 10'000.0, 0.0);
                    if (keeps_budget) {
                        std::string& source = sources.try_emplace(item, "").first->second;
                        source += (source.empty() ? "" : " + ") + decision->name;
                    }
                }
            }
        }
        std::vector<BudgetLine> budget;
        const auto note = [&](const std::string& item, double amount, const std::string& source) {
            if (keeps_budget && std::abs(amount) >= 0.5) {
                budget.push_back(BudgetLine{item, money(amount), source});
            }
        };
        for (const auto& [item, value] : now) {
            if (item.starts_with(expense_prefix)) {
                note(item, value, sources[item]);
            }
        }
        double repaid = 0.0;
        double care = 0.0;
        double fallen = 1.0;
        double at_once = 0.0;
        for (const Decision* decision : chosen) {
            const int since = age - start_of(*decision);
            if (since < 0) {
                continue;
            }
            if (age < medicare_age && !is_over(*decision, age)) {
                care += static_cast<double>(effect(*decision, "health_until_65"));
                note("health_until_65", static_cast<double>(effect(*decision, "health_until_65")), decision->name);
            }
            if (!is_over(*decision, age)) {
                care += static_cast<double>(effect(*decision, "partner_costs")) + kids_cost(*decision, since) + kids_cost(*decision, since - kids_apart);
                note("partner_costs", static_cast<double>(effect(*decision, "partner_costs")), decision->name);
                for (const char* item : {"kids_daycare", "kids_tuition", "kids_school", "kids_college"}) {
                    note(item, kids_cost(*decision, since, item) + kids_cost(*decision, since - kids_apart, item), decision->name);
                }
            }
            const double price = static_cast<double>(effect(*decision, "asset_price"));
            const double rise = effect(*decision, "asset_growth") / 10'000.0;
            const double paid = price * grown(rise, years - since);
            const double down = std::clamp(effect(*decision, "asset_down", 10'000) / 10'000.0, 0.0, 1.0);
            const double help = std::max(static_cast<double>(effect(*decision, "asset_help")), 0.0) * grown(rate("raise"), years - since);
            const double upfront = std::max(paid * down - help, 0.0);
            const double given = std::max(help - paid * down, 0.0);
            const Mortgage mortgage{std::max(paid * (1.0 - down) - given, 0.0), std::max(effect(*decision, "asset_rate") / 120'000.0, 0.0)};
            assets += price * grown(rise, years) - mortgage.owed(since);
            repaid += since < mortgage_years ? mortgage.payment() * 12.0 : 0.0;
            note("mortgage", since < mortgage_years ? mortgage.payment() * 12.0 / prices : 0.0, decision->name);
            if (since == 0) {
                at_once += (effect(*decision, "one_off") + effect(*decision, "partner_savings")) * prices - upfront;
                fallen *= 1.0 - std::clamp(effect(*decision, "market_drop") / 10'000.0, 0.0, 1.0);
            }
        }
        savings.open = (savings.open > 0.0 ? savings.open * fallen : savings.open) + at_once;
        savings.retirement *= fallen;
        savings.cover(std::clamp(rate("withdraw_tax"), 0.0, 0.8) + (age < penalty_age ? early_penalty : 0.0));
        const double net_worth = savings.total();

        const double contributed = amount_of(now, "retirement");
        double invested = amount_of(now, "pay") + contributed - care;
        for (const auto& [item, value] : now) {
            invested -= item.starts_with(expense_prefix) ? value : 0.0;
        }
        invested -= repaid / prices;
        step.years.push_back(LifeYear{age, money(invested * prices), money(net_worth), money(assets), money(invested),
                                      money(net_worth / prices), money(assets / prices), money(contributed * prices),
                                      money(contributed), money(amount_of(now, "pay")),
                                      money(amount_of(now, "expense:Rent / owning") + repaid / prices),
                                      money(amount_of(now, "pay") + contributed - invested), money(partner_pay), prices, std::move(budget), std::move(income)});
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

LifeStep walk(const Amounts& base, std::vector<const Decision*> path, int current, Savings savings, bool keeps_budget = false) {
    const auto place = std::find_if(path.begin(), path.end(), [](const Decision* decision) { return is_social_security(*decision); });
    if (place == path.end()) {
        return walk_as_given(base, path, current, savings, keeps_budget);
    }
    Decision benefits = **place;
    work_out_benefits(benefits, base, path, current);
    *place = &benefits;
    return walk_as_given(base, path, current, savings, keeps_budget);
}

bool is_same_stage(const LifeYear& before, const LifeYear& after) {
    const auto is_near = [](Money a, Money b) {
        const double most = static_cast<double>(std::max(std::abs(a.cents), std::abs(b.cents)));
        return static_cast<double>(std::abs(a.cents - b.cents)) <= std::max(most * same_stage, 100.0);
    };
    const auto is_same = [&](const std::vector<BudgetLine>& a, const std::vector<BudgetLine>& b) {
        return std::equal(a.begin(), a.end(), b.begin(), b.end(), [&](const BudgetLine& x, const BudgetLine& y) {
            return x.item == y.item && x.source == y.source && is_near(x.amount, y.amount);
        });
    };
    return is_near(before.contributed_today, after.contributed_today) && is_same(before.income, after.income) &&
           is_same(before.budget, after.budget);
}

std::vector<Stage> split_stages(const LifeStep& step) {
    std::vector<Stage> stages;
    for (std::size_t i = 0; i < step.years.size(); ++i) {
        const LifeYear& year = step.years[i];
        if (i > 0 && is_same_stage(step.years[i - 1], year)) {
            stages.back().last_age = year.age;
        } else {
            stages.push_back(Stage{year.age, year.age, year.pay_today - year.partner_today, year.partner_today, year.contributed_today, year.budget, year.income});
        }
    }
    return stages;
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
    if (const std::optional<int> end = end_age(moved, path, current)) {
        last = std::min(last, *end - 1);
    }
    path[index] = &moved;
    std::int64_t leave = 0;
    for (const Decision* decision : path) {
        leave = std::max(leave, effect(*decision, "leave"));
    }
    for (int age = first; age <= last; ++age) {
        moved.from_age = age;
        const LifeStep step = walk(base, path, current, start);
        const LifeYear& final = step.years.back();
        if (!step.runs_out && (final.net_worth_today + final.assets_today).cents >= leave) {
            return age;
        }
    }
    return std::nullopt;
}

}

namespace {

std::string_view template_value(const Template* kind, std::string_view item) {
    if (kind != nullptr) {
        for (const auto& [name, value] : kind->effects) {
            if (name == item) {
                return value;
            }
        }
    }
    return {};
}

LifeValue* find_value(std::vector<LifeValue>& values, std::string_view item) {
    const auto found = std::find_if(values.begin(), values.end(), [&](const LifeValue& entry) { return entry.item == item; });
    return found == values.end() ? nullptr : &*found;
}

bool has_effect(Decision& decision, std::string_view item) {
    return find_value(decision.effects, item) != nullptr;
}

bool is_typed_effect(Decision& decision, std::string_view item) {
    const LifeValue* found = find_value(decision.effects, item);
    return found != nullptr && found->is_typed;
}

Pay work_out_pay(std::vector<LifeValue>& values, const std::string& comp, const std::string& pay,
                 const std::string& retirement, const PayRules& rules, bool needs_typed,
                 bool keeps_retirement) {
    const LifeValue* given = find_value(values, comp);
    Pay result;
    result.is_given = given != nullptr && given->value > 0 && (!needs_typed || given->is_typed);
    if (result.is_given) {
        result.check = paycheck(Money{given->value}, rules);
        put(values, pay, result.check.take_home.cents, false);
        if (!keeps_retirement) {
            put(values, retirement, (result.check.own_401k + result.check.match).cents, false);
        }
        return result;
    }
    const LifeValue* left = find_value(values, pay);
    const std::int64_t whole = 100'000;
    const Money total = total_for(Money{left == nullptr ? 0 : left->value}, rules);
    result.check = paycheck(Money{(total.cents + whole / 2) / whole * whole}, rules);
    put(values, comp, result.check.total.cents, false);
    return result;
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
            decision->kind = cells[3].empty() ? name : cells[3];
            continue;
        }
        if (kind == "decision" && item == until_decision) {
            decision->until_decision = cells[3];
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
        } else if (item == "for_years") {
            decision->for_years = static_cast<int>(*value);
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
             {"own_401k", 600},
             {"match_401k", 600},
             {"married", 0},
             {"pay", 0},
             {"retirement", today.contributed.cents}}) {
        const auto known = std::find_if(result.base.begin(), result.base.end(),
                                        [&](const LifeValue& entry) { return entry.item == item; });
        if (known == result.base.end() || known->is_typed) {
            put(result.base, item, known == result.base.end() || known->fallback == 0 ? value : known->fallback, false);
        }
    }
    const auto fill_base = [&] {
        for (const LifeValue& entry : result.base) {
            base[entry.item] = static_cast<double>(entry.value);
        }
    };
    fill_base();
    const PayRules rules = rules_of(base);
    result.pay = work_out_pay(result.base, "comp", "pay", "retirement", rules, true, false);
    fill_base();
    std::vector<Decision*> filling;
    for (Decision& decision : result.decisions) {
        if (!decision.is_from_age_typed) {
            decision.from_age = decision.from_age_fallback;
        }
        filling.push_back(&decision);
    }
    const int now = base.contains("current_age") ? static_cast<int>(base["current_age"]) : age_from_birth.value_or(0);
    const auto begins = [&](const Decision& decision) { return std::max(decision.from_age.value_or(now), now); };
    std::stable_sort(filling.begin(), filling.end(), [&](const Decision* a, const Decision* b) {
        return std::pair{begins(*a), !has_partner(*a)} < std::pair{begins(*b), !has_partner(*b)};
    });
    const auto finishes = [&](const Decision& decision) {
        if (sets_pay(decision) && is_job_kind(decision.kind)) {
            return oldest_age + 1;
        }
        for (const Decision* other : filling) {
            if (other->is_on && other->name == decision.until_decision) {
                return begins(*other);
            }
        }
        return decision.for_years ? begins(decision) + *decision.for_years : decision.until_age.value_or(oldest_age + 1);
    };
    std::vector<const Decision*> filled;
    const auto last_with = [&](const Decision& decision, const std::string& item) {
        const Decision* last = nullptr;
        const bool skips_kids = waits_for_kids(decision, item);
        for (const Decision* other : filled) {
            if (has_item(*other, item) && finishes(*other) > begins(decision) - 1 && !(skips_kids && other->kind == "Have kids")) {
                last = other;
            }
        }
        return last;
    };
    for (Decision* const filling_now : filling) {
        Decision& decision = *filling_now;
        const Template* kind = find_template(decision.kind);
        decision.about = kind == nullptr ? "" : std::string{kind->about};
        const int years = decision.from_age.value_or(now) - now;
        const auto fill = [&](bool is_price) {
            for (const LifeValue& change : std::vector<LifeValue>{decision.effects}) {
                const std::pair<std::string, std::string> key{decision.name, change.item};
                if ((change.item == "asset_price") == is_price && (!defaults.contains(key) || unchanged.contains(key))) {
                    const Decision* last = last_with(decision, change.item);
                    if (change.item == "partner_pay") {
                        const Decision* wedding = last_with(decision, "partner_comp");
                        const bool is_newer = last != nullptr && (wedding == nullptr || begins(*last) >= begins(*wedding));
                        const std::int64_t earned = is_newer ? effect(*last, "partner_pay") : wedding != nullptr ? effect(*wedding, "partner_comp") : 7'800'000;
                        put(decision.effects, change.item, earned, false);
                        continue;
                    }
                    Amounts spent = base;
                    if (change.item.starts_with(set_prefix)) {
                        double& amount = spent[change.item.substr(set_prefix.size())];
                        if (last != nullptr) {
                            amount = static_cast<double>(effect(*last, change.item));
                        } else if (change.item.starts_with("set:expense:") && !waits_for_kids(decision, change.item)) {
                            amount *= grown(amount_of(base, "creep") / 10'000.0, std::max(years, 0));
                        }
                    }
                    put(decision.effects, change.item, usual_value(decision, kind, spent, change.item, last != nullptr ? 0 : years), false);
                }
            }
        };
        fill(true);
        fill(false);
        const Decision* last_job = last_with(decision, "set:pay");
        const Pay earned = last_job == nullptr ? result.pay : last_job->pay.value_or(Pay{});
        const std::int64_t taken_home = effect(decision, "set:pay");
        if (has_effect(decision, "comp") || taken_home > 0) {
            if (decision.kind == "Change jobs" && !is_typed_effect(decision, "set:pay") && !has_effect(decision, "comp")) {
                put(decision.effects, "comp", earned.check.total.cents, false);
                decision.pay = Pay{false, earned.check};
            } else {
                const std::string_view usual = template_value(kind, "comp");
                if (!usual.empty() && !has_effect(decision, "comp") && !is_typed_effect(decision, "set:pay")) {
                    put(decision.effects, "comp", parse_value(Unit::Dollars, std::string{usual}).value_or(0), false);
                }
                decision.pay = work_out_pay(decision.effects, "comp", "set:pay", "set:retirement", rules, false,
                                            !template_value(kind, "set:retirement").empty());
            }
        }
        for (LifeValue& change : decision.effects) {
            if (change.item == "comp") {
                change.before = earned.check.total.cents;
            } else if (change.item.starts_with(set_prefix) && !change.item.starts_with("set:expense:")) {
                const Decision* last = last_with(decision, change.item);
                change.before = last != nullptr ? effect(*last, change.item) : std::llround(amount_of(base, change.item.substr(set_prefix.size())));
            }
        }
        if (decision.is_on) {
            filled.push_back(&decision);
        }
    }
    result.current_age = age_from_birth;
    if (base.contains("current_age")) {
        result.current_age = static_cast<int>(base["current_age"]);
    }
    if (!result.current_age) {
        return result;
    }
    for (Decision& decision : result.decisions) {
        decision.is_job = sets_pay(decision) && is_job_kind(decision.kind);
        if (decision.is_job) {
            decision.until_age.reset();
            decision.for_years.reset();
            decision.until_decision.clear();
        }
        if (decision.for_years) {
            decision.until_age = start_age(decision, *result.current_age) + *decision.for_years;
        }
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
    for (Decision& decision : result.decisions) {
        if (const Decision* next = decision.is_on && decision.is_job ? next_job(decision, ordered) : nullptr) {
            decision.until_decision = next->name;
        }
    }
    for (Decision& decision : result.decisions) {
        if (has_partner(decision)) {
            decision.partner = partner_at(base, ordered, decision, start_age(decision, *result.current_age), *result.current_age);
        } else if (decision.is_on && has_item(decision, "partner_pay")) {
            const int age = start_age(decision, *result.current_age);
            if (const Decision* marriage = marriage_at(ordered, age, *result.current_age)) {
                decision.partner = partner_at(base, ordered, *marriage, age, *result.current_age);
            }
        }
    }
    for (Decision& decision : result.decisions) {
        if (is_social_security(decision)) {
            work_out_benefits(decision, base, ordered, *result.current_age);
        }
    }
    std::vector<const Decision*> chosen;
    result.steps.push_back(walk(base, chosen, *result.current_age, start, ordered.empty()));
    for (const Decision* decision : ordered) {
        chosen.push_back(decision);
        result.steps.push_back(walk(base, chosen, *result.current_age, start, chosen.size() == ordered.size()));
        result.steps.back().decision = decision->name;
    }
    result.stages = split_stages(result.steps.back());
    for (Decision& decision : result.decisions) {
        const int earlier = start_age(decision, *result.current_age) - *result.current_age - 1;
        const std::vector<LifeYear>& years = result.steps.back().years;
        for (LifeValue& change : decision.effects) {
            if (!change.item.starts_with("set:expense:")) {
                continue;
            }
            const std::string cost = change.item.substr(set_prefix.size());
            change.before = std::llround(amount_of(base, cost));
            if (earlier >= 0 && !years.empty()) {
                const std::vector<BudgetLine>& budget = years[std::min(static_cast<std::size_t>(earlier), years.size() - 1)].budget;
                const auto line = std::find_if(budget.begin(), budget.end(), [&](const BudgetLine& known) { return known.item == cost; });
                change.before = line == budget.end() ? 0 : line->amount.cents;
            }
        }
    }
    for (const Decision* decision : ordered) {
        std::vector<const Decision*> others = ordered;
        std::erase(others, decision);
        result.without.push_back(walk(base, others, *result.current_age, start));
        result.without.back().decision = decision->name;
    }
    const auto last_job = std::find_if(ordered.rbegin(), ordered.rend(), [](const Decision* decision) { return decision->is_job; });
    if (last_job != ordered.rend() && effect(**last_job, "set:pay", 1) == 0 &&
        start_age(**last_job, *result.current_age) <= static_cast<int>(base["end_age"])) {
        Decision struck = **last_job;
        struck.effects.push_back({.item = "market_drop", .value = std::llround(base["crash"])});
        std::vector<const Decision*> path = ordered;
        std::replace(path.begin(), path.end(), *last_job, static_cast<const Decision*>(&struck));
        result.crashed = walk(base, path, *result.current_age, start);
        result.crashed->decision = struck.name;
    }
    Amounts whole_life = base;
    result.lasts_to = std::max(static_cast<int>(base["end_age"]), long_life);
    whole_life["end_age"] = result.lasts_to;
    const LifeStep whole = walk(whole_life, chosen, *result.current_age, start);
    if (!whole.runs_out && !whole.years.empty()) {
        result.left_in_home = whole.years.back().assets_today;
        result.left_behind = whole.years.back().net_worth_today + whole.years.back().assets_today;
    }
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
    check(result);
    result.mistake = recheck(result, result.steps.back(), today, false);
    if (!result.mistake && result.crashed) {
        result.mistake = recheck(result, *result.crashed, today, true);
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
    if (kind == "decision" && ends(item) && has_decision(*table, name)) {
        if (item == until_decision && !value.empty() && (value == name || !has_decision(*table, value))) {
            return std::unexpected("that has to end with another decision");
        }
        if (item == "for_years" && !value.empty() && parse_value(Unit::Age, value).value_or(0) < 1) {
            return std::unexpected("that has to last at least a year");
        }
        std::erase_if(table->rows, [&](const std::vector<std::string>& cells) {
            return cells[1] == name && ends(cells[2]) && (item == until_decision || cells[2] != item);
        });
        if (item == until_decision) {
            if (!value.empty()) {
                table->rows.push_back({kind, name, item, value});
            }
            return save_life(data_dir, *table);
        }
    }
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
            const std::vector<std::string> fallback = {"default", name, item, owner == "base" ? "0" : ""};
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
    if (const auto fine = allowed(item, *unit, *parsed); !fine) {
        return fine;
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
        if (entry.is_offered) {
            names.emplace_back(entry.name);
        }
    }
    return names;
}

std::expected<void, std::string> add_decision(const std::filesystem::path& data_dir, const std::string& template_name,
                                              const std::string& name) {
    const Template* found = find_template(template_name);
    if (found == nullptr) {
        return std::unexpected("there is no such kind of decision");
    }
    auto table = read_life(data_dir);
    if (!table) {
        return std::unexpected(table.error());
    }
    if (name.empty() || has_decision(*table, name)) {
        return std::unexpected("that needs a name that is not already used");
    }
    table->rows.push_back({"decision", name, "", template_name});
    table->rows.push_back({"decision", name, "on", "1"});
    for (const auto& [item, value] : found->effects) {
        table->rows.push_back({"default", name, std::string{item}, std::string{is_when(item) ? value : ""}});
    }
    if (template_name == "Get married") {
        std::set<std::string> costs;
        for (const std::vector<std::string>& cells : table->rows) {
            if (cells[1].empty() && cells[2].starts_with(expense_prefix)) {
                costs.insert(std::string{set_prefix} + cells[2]);
            }
        }
        for (const std::string& item : costs) {
            table->rows.push_back({"default", name, item, ""});
        }
    }
    if (template_name == "Have kids") {
        table->rows.push_back({"decision", name, "for_years", std::to_string(kids_years)});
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
        if (cells[2] == until_decision && cells[3] == from) {
            cells[3] = to;
        }
        if (cells[1] == from) {
            cells[3] = cells[2].empty() && cells[3].empty() ? from : cells[3];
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
        return cells[1] == name || (cells[2] == until_decision && cells[3] == name);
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
