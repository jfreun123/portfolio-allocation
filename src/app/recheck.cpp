#include "app/recheck.hpp"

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
    const int age = static_cast<int>(std::llround(number(period.decision->effects, "asset_sold") * 100.0));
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
    home.upfront = help > home.value ? home.value - help : std::max(down - help, 0.0);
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

}

std::optional<int> recheck(const Life& life, const LifeStep& step, const Holdings& today) {
    if (!life.current_age) {
        return std::nullopt;
    }
    const int now = *life.current_age;
    const std::vector<LifeValue>& base = life.base;
    const std::vector<Period> path = periods(life);
    const double inflation = percent(base, "raise");
    const PayRules rules{number(base, "married") != 0.0, std::max(percent(base, "own_401k"), 0.0),
                         std::max(percent(base, "match_401k"), 0.0)};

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

    const double everything = given(base, "start").value_or(today.net_worth.cents / 100.0);
    const double share = today.net_worth.cents > 0
                             ? std::clamp(static_cast<double>(today.retirement.cents) / today.net_worth.cents, 0.0, 1.0)
                             : 0.0;
    double locked = everything * share;
    double open = everything - locked;
    double prices = 1.0;
    double lifestyle = 1.0;
    std::map<int, double> lifestyle_at;
    std::vector<Home> homes;

    for (const LifeYear& year : step.years) {
        const int age = year.age;
        lifestyle_at[age] = lifestyle;
        const auto decider = [&](const std::string& target) {
            const Period* last = nullptr;
            const bool owns = std::any_of(path.begin(), path.end(), [&](const Period& period) {
                return period.covers(age) && number(period.decision->effects, "asset_price") > 0.0 && age < sells_at(period);
            });
            const bool has_kids = std::any_of(path.begin(), path.end(), [&](const Period& period) {
                return period.covers(age) && period.decision->kind == "Have kids" && given(period.decision->effects, "set:" + target);
            });
            for (const Period& period : path) {
                if (has_kids && is_expense(target) && (period.decision->kind == "Retire / FI" || period.decision->kind == "Get married")) {
                    continue;
                }
                const bool is_renter = number(period.decision->effects, "asset_price") <= 0.0;
                if (period.covers(age) && given(period.decision->effects, "set:" + target) && !(target == rent && (is_renter ? owns : age >= sells_at(period)))) {
                    last = &period;
                }
            }
            return last;
        };
        const auto amount = [&](const std::string& target) {
            const auto crept_since = [&](int set_at) { return is_expense(target) ? lifestyle / lifestyle_at.at(set_at) : 1.0; };
            const Period* chosen = decider(target);
            double total = chosen != nullptr ? number(chosen->decision->effects, "set:" + target) * crept_since(chosen->from)
                                             : number(base, target) * crept_since(now);
            if (target == "pay" && chosen != nullptr) {
                total += taught(*chosen, age, rules).added;
            }
            for (const Period& period : path) {
                total += period.covers(age) ? number(period.decision->effects, "add:" + target) * crept_since(period.from) : 0.0;
            }
            return total;
        };

        const Period* job = decider("pay");
        const double earned = job != nullptr ? number(job->decision->effects, "set:pay") : number(base, "pay");
        double pay = amount("pay");
        double saved = amount("retirement");
        double housing = 0.0;
        double spent = 0.0;
        for (const std::string& cost : costs) {
            double value = amount(cost);
            for (const Period& period : path) {
                const std::vector<LifeValue>& effects = period.decision->effects;
                if (period.covers(age) && given(effects, "spending") && !given(effects, "set:" + cost) && !given(effects, "add:" + cost)) {
                    value *= std::max(percent(effects, "spending"), 0.0);
                }
            }
            (cost == rent ? housing : spent) += value;
        }

        const bool is_married = std::any_of(path.begin(), path.end(), [&](const Period& period) {
            return period.covers(age) && given(period.decision->effects, "partner_comp");
        });
        for (const Period& period : path) {
            pay += period.covers(age) && is_married ? number(period.decision->effects, "partner_benefit") : 0.0;
        }

        const Money own = job == nullptr         ? life.pay.check.total
                          : job->decision->pay ? taught(*job, age, rules).total
                                               : Money{};
        Money household = own;
        double once = 0.0;
        double kept = 1.0;
        for (const Period& period : path) {
            const std::vector<LifeValue>& effects = period.decision->effects;
            if (period.covers(age)) {
                spent += age < medicare_age ? number(effects, "health_until_65") : 0.0;
                spent += number(effects, "partner_costs");
                int kid_age = age - period.from;
                const auto whole = [&](const std::string& item, int missing) { return static_cast<int>(std::llround(number(effects, item, missing / 100.0) * 100.0)); };
                for (int left = whole("kids_count", usual_kids); left > 0; --left) {
                    spent += for_one_kid(effects, kid_age);
                    kid_age -= whole("kids_apart", usual_kids_apart);
                }
                if (given(effects, "partner_comp")) {
                    const Period* theirs = &period;
                    for (const Period& change : path) {
                        if (given(change.decision->effects, "partner_pay") && change.from <= age && change.from >= theirs->from) {
                            theirs = &change;
                        }
                    }
                    const std::vector<LifeValue>& job_now = theirs->decision->effects;
                    const double earns = number(job_now, theirs == &period ? "partner_comp" : "partner_pay");
                    const bool is_working = age < std::llround(number(job_now, "partner_until", long_life / 100.0) * 100.0);
                    const Money theirs_now = is_working ? Money{std::llround(earns * 100.0)} : Money{};
                    household = household + theirs_now;
                    const Partner adds = partner_adds(own, theirs_now, rules);
                    pay += adds.take_home.cents / 100.0;
                    saved += adds.saved.cents / 100.0;
                }
            }
            if (age == period.from) {
                once += (number(effects, "one_off") + number(effects, "partner_savings")) * prices;
                kept *= 1.0 - std::clamp(percent(effects, "market_drop"), 0.0, 1.0);
                if (number(effects, "asset_price") > 0.0) {
                    homes.push_back(buy(period, now, inflation));
                    once -= homes.back().upfront;
                }
            }
        }

        for (const Home& home : homes) {
            if (age == home.sold) {
                const double after_costs = home.value - home.value * cost_of_selling;
                const double untaxed = rules.is_married || is_married ? untaxed_gain_married : untaxed_gain_alone;
                once += after_costs - home.owed - home_gain_tax * std::max(after_costs - home.paid - untaxed, 0.0);
            }
        }
        std::erase_if(homes, [&](const Home& home) { return age >= home.sold; });
        open = (open > 0.0 ? open * kept : open) + once;
        locked *= kept;
        if (open < 0.0 && locked > 0.0) {
            const double left = 1.0 - std::clamp(percent(base, "withdraw_tax"), 0.0, 0.8) - (age < penalty_age ? early_penalty : 0.0);
            const double needed = -open / left;
            open = needed <= locked ? 0.0 : open + locked * left;
            locked = std::max(locked - needed, 0.0);
        }
        double owned = 0.0;
        double interest = 0.0;
        for (const Home& home : homes) {
            owned += home.value - home.owed;
            housing += age - home.bought < mortgage_years ? home.monthly * 12.0 / prices : 0.0;
            interest += age - home.bought < mortgage_years ? deductible_interest(home) / prices : 0.0;
        }
        PayRules filing = rules;
        filing.is_married = rules.is_married || is_married;
        for (const Period& period : path) {
            pay += pension_kept(period, age, inflation, household, filing);
        }
        pay += tax_saved_by_interest(household, Money{std::llround(interest * 100.0)}, prices, filing).cents / 100.0;

        const auto differs = [](Money shown, double worked_out) { return std::abs(shown.cents / 100.0 - worked_out) > 1.0; };
        if (differs(year.pay_today, pay) || differs(year.housing_today, housing) || differs(year.costs_today, housing + spent) ||
            differs(year.contributed_today, saved) || differs(year.net_worth, open + locked) || differs(year.assets, owned) ||
            differs(year.net_worth_today, (open + locked) / prices) || std::abs(year.prices - prices) > 1e-6) {
            return age;
        }

        const auto total = [](const std::vector<BudgetLine>& lines) {
            return std::accumulate(lines.begin(), lines.end(), 0.0, [](double sum, const BudgetLine& line) { return sum + line.amount.cents / 100.0; });
        };
        if ((!year.budget.empty() && std::abs(total(year.budget) - housing - spent) > 1.0) ||
            (!year.income.empty() && std::abs(total(year.income) - pay) > 1.0)) {
            return age;
        }

        const double growth = amount("growth") / 100.0;
        open += (open > 0.0 ? open * growth * (1.0 - percent(base, "tax_drag")) : 0.0) + (pay - housing - spent) * prices;
        locked += locked * growth + saved * prices;
        std::for_each(homes.begin(), homes.end(), live_a_year);
        lifestyle *= earned > 0.0 ? 1.0 + percent(base, "creep") : 1.0;
        prices *= 1.0 + inflation;
    }
    return std::nullopt;
}

}
