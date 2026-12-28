#include "app/life/recheck.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace portfolio::app {

namespace {

constexpr int never = std::numeric_limits<int>::max();
const std::string rent = "expense:Rent / owning";

struct Period {
    const Decision* decision = nullptr;
    int from = 0;
    int until = never;

    bool covers(int age) const { return age >= from && age < until; }
};

struct Home {
    const Decision* decision = nullptr;
    int bought = 0;
    double value = 0.0;
    double owed = 0.0;
    double monthly = 0.0;
    double upfront = 0.0;
    double paid = 0.0;
    int sold = never;
};

std::optional<double> given(const std::vector<LifeValue>& values, const std::string& item) {
    for (const LifeValue& value : values) {
        if (value.item == item) {
            return static_cast<double>(value.value) / 100.0;
        }
    }
    return std::nullopt;
}

double number(const std::vector<LifeValue>& values, const std::string& item, double missing = 0.0) {
    return given(values, item).value_or(missing);
}

double percent(const std::vector<LifeValue>& values, const std::string& item, double missing = 0.0) {
    return number(values, item, missing * 100.0) / 100.0;
}

int whole(const std::vector<LifeValue>& values, const std::string& item, int missing) {
    return static_cast<int>(std::llround(number(values, item, missing / 100.0) * 100.0));
}

Money total(const std::vector<BudgetLine>& lines) {
    return std::accumulate(lines.begin(), lines.end(), Money{}, [](Money sum, const BudgetLine& line) { return sum + line.amount; });
}

bool differs(Money shown, double worked_out) {
    return std::abs(static_cast<double>(shown.cents) / 100.0 - worked_out) > 1.0;
}

bool is_expense(const std::string& item) {
    return item.starts_with("expense:");
}

std::vector<Period> periods(const Life& life) {
    const int now = *life.current_age;
    std::vector<Period> path;
    for (const Decision& decision : life.decisions) {
        if (decision.is_on) {
            path.push_back({&decision, std::max(now, decision.from_age.value_or(now)), decision.until_age.value_or(never)});
        }
    }
    std::stable_sort(path.begin(), path.end(), [](const Period& a, const Period& b) {
        return a.decision->from_age.value_or(0) < b.decision->from_age.value_or(0);
    });
    for (Period& period : path) {
        if (period.decision->until_decision.empty()) {
            continue;
        }
        period.until = never;
        for (const Period& other : path) {
            if (other.decision != period.decision && other.decision->name == period.decision->until_decision) {
                period.until = other.from;
            }
        }
    }
    return path;
}

int sells_at(const Period& period) {
    const int age = whole(period.decision->effects, "asset_sold", 0);
    return age > period.from ? age : never;
}

struct Taught {
    Money total;
    double added = 0.0;
};

Taught taught(const Period& job, int age, const PayRules& rules) {
    const Decision& decision = *job.decision;
    const Money first = decision.pay ? decision.pay->check.total : Money{};
    if (decision.kind != "Become a teacher" || number(decision.effects, "pay_steps") == 0.0) {
        return {first, 0.0};
    }
    static const std::vector<std::pair<int, double>> pay_from = {
        {0, 80'166}, {1, 81'584}, {2, 82'184}, {3, 83'247}, {4, 84'164}, {5, 87'355}, {6, 92'569}, {7, 102'262.5}, {8, 104'967},
        {10, 109'604}, {13, 112'761}, {15, 119'425}, {18, 121'176}, {20, 134'106}, {22, 141'384}};
    double times = 1.0;
    for (const auto& [years, pay] : pay_from) {
        times = age - job.from >= years ? pay / 80'166.0 : times;
    }
    const Money total{std::llround(first.cents * times)};
    const PayRules own{rules.is_married, 0.06, 0.0};
    return {total, (paycheck(total, own).take_home - paycheck(first, own).take_home).cents / 100.0};
}

double pension_kept(const Period& job, int age, double inflation, Money household, const PayRules& filing) {
    const std::vector<LifeValue>& effects = job.decision->effects;
    if (job.decision->kind != "Become a teacher" || !given(effects, "pension") || job.until == never) {
        return 0.0;
    }
    const int years = job.until - job.from;
    int from = std::max(job.until, 63);
    if (years >= 30 && job.until >= 58) {
        from = job.until;
    }
    if (age < from) {
        return 0.0;
    }
    double prices = 1.0;
    double paid = number(effects, "pension");
    for (int year = from + 1; year <= age; ++year) {
        prices *= 1.0 + inflation;
        paid += year >= from + 5 ? std::min(paid, 18'000.0) * std::min(std::max(inflation / 2.0, 0.01), 0.03) : 0.0;
    }
    const Money today{std::llround(paid / prices * 100.0)};
    return (today - (paycheck(household + today, filing).federal - paycheck(household, filing).federal)).cents / 100.0;
}

Home buy(const Period& period, int now, double inflation) {
    const std::vector<LifeValue>& effects = period.decision->effects;
    Home home{period.decision, period.from, number(effects, "asset_price")};
    double help = std::max(number(effects, "asset_help"), 0.0);
    for (int age = now; age < period.from; ++age) {
        home.value *= 1.0 + percent(effects, "asset_growth");
        help *= 1.0 + inflation;
    }
    home.paid = home.value;
    home.sold = sells_at(period);
    const double down = home.value * std::clamp(percent(effects, "asset_down", 1.0), 0.0, 1.0);
    home.upfront = std::max(down - help, 0.0);
    home.owed = std::max(home.value - down - std::max(help - down, 0.0), 0.0);
    const double rate = std::max(percent(effects, "asset_rate"), 0.0) / 12.0;
    double factor = 0.0;
    double worth = 1.0;
    for (int month = 0; month < mortgage_years * 12; ++month) {
        worth /= 1.0 + rate;
        factor += worth;
    }
    home.monthly = home.owed / factor;
    return home;
}

void live_a_year(Home& home) {
    const double rate = std::max(percent(home.decision->effects, "asset_rate"), 0.0) / 12.0;
    for (int month = 0; month < 12 && home.owed > 0.0; ++month) {
        home.owed = std::max(home.owed * (1.0 + rate) - home.monthly, 0.0);
    }
    home.value *= 1.0 + percent(home.decision->effects, "asset_growth");
}

double deductible_interest(Home home) {
    const double rate = std::max(percent(home.decision->effects, "asset_rate"), 0.0) / 12.0;
    const double owed_before = home.owed;
    double interest = 0.0;
    for (int month = 0; month < 12 && home.owed > 0.0; ++month) {
        interest += home.owed * rate;
        home.owed = std::max(home.owed * (1.0 + rate) - home.monthly, 0.0);
    }
    const double usual = (owed_before + home.owed) / 2.0;
    return usual > deductible_debt ? interest * deductible_debt / usual : interest;
}

double for_one_kid(const std::vector<LifeValue>& effects, int age) {
    if (age < 0 || age >= college_from + college_years) {
        return 0.0;
    }
    if (age < school_from) {
        return number(effects, "kids_daycare");
    }
    return age < college_from ? number(effects, "kids_school") + number(effects, "kids_tuition") : number(effects, "kids_college");
}

std::set<std::string> all_costs(const std::vector<LifeValue>& base, const std::vector<Period>& path) {
    std::set<std::string> costs;
    for (const LifeValue& value : base) {
        if (is_expense(value.item)) {
            costs.insert(value.item);
        }
    }
    for (const Period& period : path) {
        for (const LifeValue& change : period.decision->effects) {
            const std::string target = change.item.substr(std::min<std::size_t>(4, change.item.size()));
            if ((change.item.starts_with("set:") || change.item.starts_with("add:")) && is_expense(target)) {
                costs.insert(target);
            }
        }
    }
    return costs;
}

bool is_kids_cost(const Period& period, int age, const std::string& target) {
    return period.covers(age) && period.decision->kind == "Have kids" && given(period.decision->effects, "set:" + target);
}

bool owns_at(const Period& period, int age) {
    return period.covers(age) && number(period.decision->effects, "asset_price") > 0.0 && age < sells_at(period);
}

struct Saved {
    double open = 0.0;
    double locked = 0.0;

    double total() const { return open + locked; }
};

struct Moment {
    int age = 0;
    double prices = 1.0;
    double lifestyle = 1.0;
};

struct Budget {
    double pay = 0.0;
    double saved = 0.0;
    double housing = 0.0;
    double spent = 0.0;
    Money household;
};

struct OnceOff {
    double moved = 0.0;
    double kept = 1.0;
};

class SecondWorkingOut {
public:
    SecondWorkingOut(const Life& life, const Holdings& today)
        : base_(life.base), path_(periods(life)), costs_(all_costs(base_, path_)), own_total_(life.pay.check.total), now_(*life.current_age),
          inflation_(percent(base_, "raise")),
          rules_{number(base_, "married") != 0.0, std::max(percent(base_, "own_401k"), 0.0), std::max(percent(base_, "match_401k"), 0.0)} {
        const double everything = given(base_, "start").value_or(static_cast<double>(today.net_worth.cents) / 100.0);
        const double share = today.net_worth.cents > 0 ? std::clamp(static_cast<double>(today.retirement.cents) / static_cast<double>(today.net_worth.cents), 0.0, 1.0) : 0.0;
        savings_ = {everything - everything * share, everything * share};
    }

    std::optional<int> first_difference(const std::vector<LifeYear>& years) {
        for (const LifeYear& year : years) {
            moment_.age = year.age;
            lifestyle_at_[year.age] = moment_.lifestyle;
            Budget budget = plain_budget();
            add_household(budget);
            OnceOff once = one_time_changes();
            sell_homes(once);
            open_year(once);
            add_homes(budget);
            if (is_different(year, budget)) {
                return year.age;
            }
            close_year(budget);
        }
        return std::nullopt;
    }

private:
    const Period* decider(const std::string& target) const {
        const bool owns = std::ranges::any_of(path_, [&](const Period& period) { return owns_at(period, moment_.age); });
        const bool has_kids = std::ranges::any_of(path_, [&](const Period& period) { return is_kids_cost(period, moment_.age, target); });
        const Period* last = nullptr;
        for (const Period& period : path_) {
            const Decision& decision = *period.decision;
            if (has_kids && is_expense(target) && (decision.kind == "Retire / FI" || decision.kind == "Get married")) {
                continue;
            }
            const bool is_renter = number(decision.effects, "asset_price") <= 0.0;
            const bool is_rent_ignored = target == rent && (is_renter ? owns : moment_.age >= sells_at(period));
            if (period.covers(moment_.age) && given(decision.effects, "set:" + target) && !is_rent_ignored) {
                last = &period;
            }
        }
        return last;
    }

    double crept_since(const std::string& target, int set_at) const {
        return is_expense(target) ? moment_.lifestyle / lifestyle_at_.at(set_at) : 1.0;
    }

    double amount(const std::string& target) const {
        const Period* chosen = decider(target);
        double total = chosen != nullptr ? number(chosen->decision->effects, "set:" + target) * crept_since(target, chosen->from)
                                         : number(base_, target) * crept_since(target, now_);
        if (target == "pay" && chosen != nullptr) {
            total += taught(*chosen, moment_.age, rules_).added;
        }
        for (const Period& period : path_) {
            total += period.covers(moment_.age) ? number(period.decision->effects, "add:" + target) * crept_since(target, period.from) : 0.0;
        }
        return total;
    }

    bool is_partnered() const {
        return std::ranges::any_of(path_, [&](const Period& period) { return period.covers(moment_.age) && given(period.decision->effects, "partner_comp"); });
    }

    PayRules filing() const {
        PayRules rules = rules_;
        rules.is_married = rules_.is_married || is_partnered();
        return rules;
    }

    Money own_total() const {
        const Period* job = decider("pay");
        if (job == nullptr) {
            return own_total_;
        }
        return job->decision->pay ? taught(*job, moment_.age, rules_).total : Money{};
    }

    Budget plain_budget() const {
        Budget budget{.pay = amount("pay"), .saved = amount("retirement"), .household = own_total()};
        for (const std::string& cost : costs_) {
            double value = amount(cost);
            for (const Period& period : path_) {
                const std::vector<LifeValue>& effects = period.decision->effects;
                if (period.covers(moment_.age) && given(effects, "spending") && !given(effects, "set:" + cost) && !given(effects, "add:" + cost)) {
                    value *= std::max(percent(effects, "spending"), 0.0);
                }
            }
            (cost == rent ? budget.housing : budget.spent) += value;
        }
        return budget;
    }

    double kids_cost(const Period& period) const {
        const std::vector<LifeValue>& effects = period.decision->effects;
        double cost = 0.0;
        int kid_age = moment_.age - period.from;
        for (int left = whole(effects, "kids_count", usual_kids); left > 0; --left) {
            cost += for_one_kid(effects, kid_age);
            kid_age -= whole(effects, "kids_apart", usual_kids_apart);
        }
        return cost;
    }

    Money partner_total(const Period& marriage) const {
        const Period* job = &marriage;
        for (const Period& change : path_) {
            if (given(change.decision->effects, "partner_pay") && change.from <= moment_.age && change.from >= job->from) {
                job = &change;
            }
        }
        const std::vector<LifeValue>& effects = job->decision->effects;
        const bool is_working = moment_.age < whole(effects, "partner_until", long_life);
        return is_working ? Money{std::llround(number(effects, job == &marriage ? "partner_comp" : "partner_pay") * 100.0)} : Money{};
    }

    void add_household(Budget& budget) const {
        const Money own = budget.household;
        const bool has_partner = is_partnered();
        for (const Period& period : path_) {
            if (!period.covers(moment_.age)) {
                continue;
            }
            const std::vector<LifeValue>& effects = period.decision->effects;
            budget.pay += has_partner ? number(effects, "partner_benefit") : 0.0;
            budget.spent += moment_.age < medicare_age ? number(effects, "health_until_65") : 0.0;
            budget.spent += number(effects, "partner_costs") + kids_cost(period);
            if (given(effects, "partner_comp")) {
                const Money theirs = partner_total(period);
                const Partner adds = partner_adds(own, theirs, rules_);
                budget.household += theirs;
                budget.pay += static_cast<double>(adds.take_home.cents) / 100.0;
                budget.saved += static_cast<double>(adds.saved.cents) / 100.0;
            }
        }
        for (const Period& period : path_) {
            budget.pay += pension_kept(period, moment_.age, inflation_, budget.household, filing());
        }
    }

    OnceOff one_time_changes() {
        OnceOff once;
        for (const Period& period : path_) {
            const std::vector<LifeValue>& effects = period.decision->effects;
            if (moment_.age != period.from) {
                continue;
            }
            once.moved += (number(effects, "one_off") + number(effects, "partner_savings")) * moment_.prices;
            once.kept *= 1.0 - std::clamp(percent(effects, "market_drop"), 0.0, 1.0);
            if (number(effects, "asset_price") > 0.0) {
                homes_.push_back(buy(period, now_, inflation_));
                once.moved -= homes_.back().upfront;
            }
        }
        return once;
    }

    void sell_homes(OnceOff& once) {
        for (const Home& home : homes_) {
            if (moment_.age == home.sold) {
                const double after_costs = home.value - home.value * cost_of_selling;
                const double untaxed = filing().is_married ? untaxed_gain_married : untaxed_gain_alone;
                once.moved += after_costs - home.owed - home_gain_tax * std::max(after_costs - home.paid - untaxed, 0.0);
            }
        }
        std::erase_if(homes_, [&](const Home& home) { return moment_.age >= home.sold; });
    }

    void open_year(const OnceOff& once) {
        savings_.open = (savings_.open > 0.0 ? savings_.open * once.kept : savings_.open) + once.moved;
        savings_.locked *= once.kept;
        if (savings_.open < 0.0 && savings_.locked > 0.0) {
            const double left = 1.0 - std::clamp(percent(base_, "withdraw_tax"), 0.0, 0.8) - (moment_.age < penalty_age ? early_penalty : 0.0);
            const double needed = -savings_.open / left;
            savings_.open = needed <= savings_.locked ? 0.0 : savings_.open + savings_.locked * left;
            savings_.locked = std::max(savings_.locked - needed, 0.0);
        }
    }

    void add_homes(Budget& budget) const {
        double interest = 0.0;
        for (const Home& home : homes_) {
            if (moment_.age - home.bought < mortgage_years) {
                budget.housing += home.monthly * 12.0 / moment_.prices;
                interest += deductible_interest(home) / moment_.prices;
            }
        }
        const Money saved = tax_saved_by_interest(budget.household, Money{std::llround(interest * 100.0)}, moment_.prices, filing());
        budget.pay += static_cast<double>(saved.cents) / 100.0;
    }

    bool is_different(const LifeYear& year, const Budget& budget) const {
        const double costs = budget.housing + budget.spent;
        const double owned = std::accumulate(homes_.begin(), homes_.end(), 0.0, [](double sum, const Home& home) { return sum + home.value - home.owed; });
        const double owed = std::accumulate(homes_.begin(), homes_.end(), 0.0, [](double sum, const Home& home) { return sum + home.owed; });
        return differs(year.pay_today, budget.pay) || differs(year.owed_today, owed / moment_.prices) || differs(year.housing_today, budget.housing) || differs(year.costs_today, costs) ||
               differs(year.contributed_today, budget.saved) || differs(year.net_worth, savings_.total()) || differs(year.assets, owned) ||
               differs(year.net_worth_today, savings_.total() / moment_.prices) || std::abs(year.prices - moment_.prices) > 1e-6 ||
               (!year.budget.empty() && differs(total(year.budget), costs)) || (!year.income.empty() && differs(total(year.income), budget.pay));
    }

    void close_year(const Budget& budget) {
        const Period* job = decider("pay");
        const double earned = job != nullptr ? number(job->decision->effects, "set:pay") : number(base_, "pay");
        const double growth = amount("growth") / 100.0;
        savings_.open += savings_.open > 0.0 ? savings_.open * growth * (1.0 - percent(base_, "tax_drag")) : 0.0;
        savings_.open += (budget.pay - budget.housing - budget.spent) * moment_.prices;
        savings_.locked += savings_.locked * growth + budget.saved * moment_.prices;
        std::ranges::for_each(homes_, live_a_year);
        moment_.lifestyle *= earned > 0.0 ? 1.0 + percent(base_, "creep") : 1.0;
        moment_.prices *= 1.0 + inflation_;
    }

    const std::vector<LifeValue>& base_;
    std::vector<Period> path_;
    std::set<std::string> costs_;
    Money own_total_;
    int now_ = 0;
    double inflation_ = 0.0;
    PayRules rules_;
    Saved savings_;
    Moment moment_;
    std::map<int, double> lifestyle_at_;
    std::vector<Home> homes_;
};

}

std::optional<int> recheck(const Life& life, const LifeStep& step, const Holdings& today) {
    return life.current_age ? SecondWorkingOut{life, today}.first_difference(step.years) : std::nullopt;
}

}
