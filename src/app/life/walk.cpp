#include "app/life/walk.hpp"

#include "app/life/home.hpp"
#include "app/life/items.hpp"
#include "app/life/kids.hpp"
#include "app/life/social_security.hpp"
#include "app/life/teaching.hpp"
#include "app/life/templates.hpp"

#include <algorithm>
#include <cmath>

namespace portfolio::app {

namespace {

constexpr double most_withdraw_tax = 0.8;

Money money(double cents) {
    return Money{std::llround(cents)};
}

struct Year {
    int age = 0;
    int since_now = 0;
    double prices = 1.0;
    bool keeps_budget = false;
    std::vector<const Decision*> active;
    std::map<const Decision*, double> crept;
    Amounts amounts;
    double partner_pay = 0.0;
    double other_costs = 0.0;
    double mortgage = 0.0;
    double home_equity = 0.0;
    double home_owed = 0.0;
    double interest = 0.0;
    std::string home;
    double at_once = 0.0;
    double kept_in_crash = 1.0;
    std::map<std::string, std::string> sources;
    std::vector<BudgetLine> income;
    std::vector<BudgetLine> budget;

    double amount_of_change(const Decision& decision, const LifeValue& change, std::string_view target) const {
        return static_cast<double>(change.value) * (is_expense(target) ? crept.at(&decision) : 1.0);
    }
    void list(std::vector<BudgetLine>& lines, std::string_view item, double amount, const std::string& source) const {
        if (keeps_budget && std::abs(amount) >= 0.5) {
            lines.push_back(BudgetLine{std::string{item}, money(amount), source});
        }
    }
    void receive(std::string_view item, double amount, const std::string& source) { list(income, item, amount, source); }
    void spend(std::string_view item, double amount, const std::string& source) {
        other_costs += amount;
        list(budget, item, amount, source);
    }
    void credit(const std::string& item, const std::string& decision) {
        if (keeps_budget) {
            std::string& source = sources[item];
            source += (source.empty() ? "" : " + ") + decision;
        }
    }
};

Amounts lived_on(const Amounts& base) {
    Amounts found;
    for (const auto& [item, amount] : base) {
        if (is_expense(item) || item == "pay" || item == "retirement" || item == "growth") {
            found.emplace(item, amount);
        }
    }
    return found;
}

Year begin_year(const Path& path, const Amounts& amounts, int age, const std::vector<double>& lifestyles, bool keeps_budget) {
    Year year;
    year.age = age;
    year.since_now = age - path.current_age;
    year.prices = grown(rate_of(path.base, "raise"), year.since_now);
    year.keeps_budget = keeps_budget;
    year.active = path.active(age);
    for (const Decision* decision : year.active) {
        year.crept[decision] = lifestyles.back() / lifestyles[static_cast<std::size_t>(path.start(*decision) - path.current_age)];
    }
    year.amounts = amounts;
    for (auto& [item, amount] : year.amounts) {
        amount *= is_expense(item) ? lifestyles.back() : 1.0;
    }
    return year;
}

bool is_overruled(const Year& year, const Path& path, const Decision& decision, std::string_view item) {
    if (item == set_rent && owns_home(decision) && !path.owns_home_at(decision, year.age)) {
        return true;
    }
    for (const Decision* other : year.active) {
        if (item == set_rent && path.owns_home_at(*other, year.age) && !owns_home(decision)) {
            return true;
        }
        if (other->kind == kinds::have_kids && has_item(*other, item) && yields_to_kids(decision, item)) {
            return true;
        }
    }
    return false;
}

void apply_sets(Year& year, const Path& path) {
    for (const Decision* decision : year.active) {
        for (const LifeValue& change : decision->effects) {
            if (!change.item.starts_with(set_prefix) || is_overruled(year, path, *decision, change.item)) {
                continue;
            }
            const std::string target = change.item.substr(set_prefix.size());
            year.amounts[target] = year.amount_of_change(*decision, change, target);
            if (target == "pay") {
                year.amounts[target] += take_home_added(*decision, year.age - path.start(*decision), pay_rules(path.base));
            }
            if (year.keeps_budget) {
                year.sources[target] = decision->name;
            }
        }
    }
}

void apply_adds(Year& year) {
    for (const Decision* decision : year.active) {
        for (const LifeValue& change : decision->effects) {
            if (!change.item.starts_with(add_prefix)) {
                continue;
            }
            const std::string target = change.item.substr(add_prefix.size());
            const double amount = year.amount_of_change(*decision, change, target);
            year.amounts[target] += amount;
            year.credit(target, decision->name);
            if (target == "pay") {
                year.receive(is_social_security(*decision) ? "benefit" : "extra", amount, decision->name);
            }
        }
    }
}

void add_partner(Year& year, const Path& path) {
    for (const Decision* decision : year.active) {
        if (!has_partner(*decision)) {
            continue;
        }
        const Partner partner = path.partner(*decision, year.age);
        const auto kept_alone = static_cast<double>((partner.take_home - partner.tax_saved).cents);
        year.amounts["pay"] += static_cast<double>(partner.take_home.cents);
        year.amounts["retirement"] += static_cast<double>(partner.saved.cents);
        year.partner_pay += kept_alone;
        year.receive("partner_pay", kept_alone, decision->name);
        year.receive("tax_saved", static_cast<double>(partner.tax_saved.cents), decision->name);
    }
    if (path.marriage(year.age) == nullptr) {
        return;
    }
    for (const Decision* decision : year.active) {
        const auto benefit = static_cast<double>(effect(*decision, "partner_benefit"));
        year.amounts["pay"] += benefit;
        year.partner_pay += benefit;
        year.receive("partner_benefit", benefit, decision->name);
    }
}

void scale_spending(Year& year) {
    for (const Decision* decision : year.active) {
        const std::int64_t kept = effect(*decision, "spending", 10'000);
        if (kept == 10'000) {
            continue;
        }
        for (auto& [item, amount] : year.amounts) {
            if (!is_expense(item)) {
                continue;
            }
            const bool is_own = has_item(*decision, std::string{set_prefix} + item) || has_item(*decision, std::string{add_prefix} + item);
            if (!is_own) {
                amount *= std::max(kept / whole_percent, 0.0);
                year.credit(item, decision->name);
            }
        }
    }
}

void list_living_costs(Year& year) {
    for (const auto& [item, amount] : year.amounts) {
        if (is_expense(item)) {
            year.list(year.budget, item, amount, year.sources[item]);
        }
    }
}

void add_other_costs(Year& year, const Decision& decision, int since) {
    if (year.age < medicare_age) {
        year.spend("health_until_65", static_cast<double>(effect(decision, "health_until_65")), decision.name);
    }
    year.spend("partner_costs", static_cast<double>(effect(decision, "partner_costs")), decision.name);
    for (const KidCost& cost : kid_costs) {
        year.spend(cost.item, kids_cost(decision, cost, since), decision.name);
    }
}

void add_home(Year& year, const Path& path, const Decision& decision, int since) {
    const double raise = rate_of(path.base, "raise");
    const std::optional<int> sold = path.sold_at(decision);
    if (sold && year.age > *sold) {
        return;
    }
    const Home home = home_after(decision, year.since_now - since, since, raise);
    if (sold && year.age == *sold) {
        const double paid = home_after(decision, year.since_now - since, 0, raise).worth;
        year.at_once += left_from_sale(home, paid, path.marriage(year.age) != nullptr || amount_of(path.base, "married") != 0.0);
        return;
    }
    year.home_equity += home.worth - home.owed;
    year.home_owed += home.owed;
    year.mortgage += home.repaid;
    year.interest += home.interest;
    if (home.interest > 0.0) {
        year.home = decision.name;
    }
    year.list(year.budget, "mortgage", home.repaid / year.prices, decision.name);
    if (since == 0) {
        year.at_once -= home.upfront;
    }
}

void add_one_time_events(Year& year, const Decision& decision) {
    year.at_once += (effect(decision, "one_off") + effect(decision, "partner_savings")) * year.prices;
    year.kept_in_crash *= 1.0 - std::clamp(effect(decision, "market_drop") / whole_percent, 0.0, 1.0);
}

void add_decision_costs(Year& year, const Path& path) {
    for (const Decision* decision : path.decisions) {
        const int since = year.age - path.start(*decision);
        if (since < 0) {
            continue;
        }
        if (path.covers(*decision, year.age)) {
            add_other_costs(year, *decision, since);
        }
        add_home(year, path, *decision, since);
        if (since == 0) {
            add_one_time_events(year, *decision);
        }
    }
}

struct Household {
    Money total;
    PayRules rules;
};

Household household_in(const Year& year, const Path& path) {
    Household household{path.own_total(year.age), pay_rules(path.base)};
    household.rules.is_married = household.rules.is_married || path.marriage(year.age) != nullptr;
    for (const Decision* decision : year.active) {
        household.total += has_partner(*decision) ? path.partner_total(*decision, year.age) : Money{};
    }
    return household;
}

void add_pension(Year& year, const Path& path) {
    for (const Decision* decision : path.decisions) {
        const std::optional<Pension> pension = pension_of(*decision, {path.start(*decision), path.end(*decision)}, rate_of(path.base, "raise"));
        if (!pension || year.age < pension->from) {
            continue;
        }
        const Money paid = money(pension_at(*pension, year.age, rate_of(path.base, "raise")));
        const auto [total, rules] = household_in(year, path);
        const auto kept = static_cast<double>(pension_after_tax(paid, total, rules).cents);
        year.amounts["pay"] += kept;
        year.receive("pension", kept, decision->name);
    }
}

void save_tax_on_interest(Year& year, const Path& path) {
    const auto [household, rules] = household_in(year, path);
    const auto saved = static_cast<double>(tax_saved_by_interest(household, money(year.interest / year.prices), year.prices, rules).cents);
    year.amounts["pay"] += saved;
    year.receive("interest_saved", saved, year.home);
}

double contributed(const Year& year) {
    return amount_of(year.amounts, "retirement");
}

double invested(const Year& year) {
    double left = amount_of(year.amounts, "pay") + contributed(year) - year.other_costs;
    for (const auto& [item, amount] : year.amounts) {
        left -= is_expense(item) ? amount : 0.0;
    }
    return left - year.mortgage / year.prices;
}

LifeYear summed_up(Year year, double net_worth) {
    const double pay = amount_of(year.amounts, "pay");
    const double saved = contributed(year);
    const double left = invested(year);
    return {.age = year.age,
            .invested = money(left * year.prices),
            .net_worth = money(net_worth),
            .assets = money(year.home_equity),
            .invested_today = money(left),
            .net_worth_today = money(net_worth / year.prices),
            .assets_today = money(year.home_equity / year.prices),
            .contributed = money(saved * year.prices),
            .contributed_today = money(saved),
            .pay_today = money(pay),
            .housing_today = money(amount_of(year.amounts, "expense:Rent / owning") + year.mortgage / year.prices),
            .costs_today = money(pay + saved - left),
            .partner_today = money(year.partner_pay),
            .owed_today = money(year.home_owed / year.prices),
            .prices = year.prices,
            .budget = std::move(year.budget),
            .income = std::move(year.income)};
}

}

void Savings::fall_to(double kept) {
    open *= open > 0.0 ? kept : 1.0;
    retirement *= kept;
}

void Savings::draw_on_retirement(double lost_to_tax) {
    if (open < 0.0 && retirement > 0.0) {
        const double taken = std::min(retirement, -open / (1.0 - lost_to_tax));
        retirement -= taken;
        open += taken * (1.0 - lost_to_tax);
    }
}

void Savings::grow(double growth, double lost_to_tax) {
    open *= open > 0.0 ? 1.0 + growth - lost_to_tax : 1.0;
    retirement *= 1.0 + growth;
}

SavingsRules::SavingsRules(const Path& path)
    : tax_drag(rate_of(path.base, "tax_drag")), withdraw_tax(std::clamp(rate_of(path.base, "withdraw_tax"), 0.0, most_withdraw_tax)) {}

void SavingsRules::open_year(Savings& savings, const Flow& flow) const {
    savings.fall_to(flow.kept);
    savings.open += flow.at_once;
    savings.draw_on_retirement(withdraw_tax + (flow.age < penalty_age ? early_penalty : 0.0));
}

void SavingsRules::close_year(Savings& savings, const Flow& flow, double growth) const {
    savings.grow(growth, flow.growth * tax_drag);
    savings.open += flow.invested - flow.saved;
    savings.retirement += flow.saved;
}

bool has_run_out(const Savings& savings) {
    return money(savings.total()) < Money{};
}

LifeStep walk(const Path& path, Savings savings, Keep keep) {
    LifeStep step;
    const Amounts amounts = lived_on(path.base);
    const double creep = rate_of(path.base, "creep");
    const SavingsRules rules{path};
    std::vector<double> lifestyles = {1.0};
    for (int age = path.current_age; age <= path.last_age(); ++age) {
        Year year = begin_year(path, amounts, age, lifestyles, keep == Keep::Budget);
        apply_sets(year, path);
        const double earned = amount_of(year.amounts, "pay");
        year.receive("pay", earned, year.sources["pay"]);
        apply_adds(year);
        add_partner(year, path);
        add_pension(year, path);
        scale_spending(year);
        list_living_costs(year);
        add_decision_costs(year, path);
        save_tax_on_interest(year, path);

        const Flow flow{.age = age,
                        .kept = year.kept_in_crash,
                        .at_once = year.at_once,
                        .growth = amount_of(year.amounts, "growth") / whole_percent,
                        .invested = invested(year) * year.prices,
                        .saved = contributed(year) * year.prices};
        rules.open_year(savings, flow);
        const double net_worth = savings.total();
        if (has_run_out(savings) && !step.runs_out) {
            step.runs_out = age;
        }
        if (step.runs_out && keep == Keep::UntilBroke) {
            return step;
        }

        rules.close_year(savings, flow, flow.growth);
        step.flows.push_back(flow);
        lifestyles.push_back(lifestyles.back() * (earned > 0.0 ? 1.0 + creep : 1.0));
        step.years.push_back(summed_up(std::move(year), net_worth));
    }
    return step;
}

LifeStep walk_with_benefits(Path path, Savings savings, Keep keep) {
    const auto place = std::find_if(path.decisions.begin(), path.decisions.end(),
                                    [](const Decision* decision) { return is_social_security(*decision); });
    if (place == path.decisions.end()) {
        return walk(path, savings, keep);
    }
    Decision benefits = **place;
    fill_benefits(benefits, path);
    *place = &benefits;
    return walk(path, savings, keep);
}

}
