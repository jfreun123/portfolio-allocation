#include "app/life/defaults.hpp"

#include "app/life/items.hpp"
#include "app/life/kids.hpp"
#include "app/life/teaching.hpp"
#include "app/life/templates.hpp"

#include <algorithm>
#include <cmath>
#include <string_view>
#include <utility>

namespace portfolio::app {

namespace {

constexpr double second_adult = 1.5;
constexpr std::int64_t groceries_for_two = 880'000;
constexpr std::int64_t average_partner_pay = 7'800'000;
constexpr std::int64_t home_fees_part = 50;
constexpr int never = oldest_age + 1;

struct KidExtra {
    std::string_view item;
    std::int64_t yearly = 0;
    bool is_in_everything_else = false;
};

constexpr KidExtra kid_extras[] = {
    {"expense:Clothes", 180'000, true},    {"expense:Shopping", 240'000, true}, {"expense:Activities", 240'000, true},
    {"expense:Personal care", 60'000, true}, {"expense:Transportation", 240'000}, {"expense:Gifts", 60'000},
    {"expense:Subscriptions", 24'000},     {"expense:Insurance", 60'000},
};

constexpr std::pair<std::string_view, std::int64_t> more_for_each_kid[] = {
    {"expense:Rent / owning", 1'440'000}, {"expense:Utilities", 30'000}, {"expense:Groceries", 400'000},
    {"expense:Vacation", 240'000},        {"expense:Health", 120'000},
};

std::int64_t for_family_of(int kids, std::string_view target, std::int64_t with_two) {
    for (const auto& [item, each] : more_for_each_kid) {
        if (item == target) {
            return with_two + (kids - usual_kids) * each;
        }
    }
    return with_two;
}

const std::map<std::string_view, std::int64_t>& usual_amounts() {
    static const std::map<std::string_view, std::int64_t> amounts = {
        {"asset_price", 120'000'000},
        {"asset_help", 10'000'000},
        {"asset_down", 2'000},
        {"asset_rate", 720},
        {"asset_sold", 70},
        {"pay_steps", 1},
        {"health_until_65", 1'400'000},
        {"kids_daycare", 2'760'000},
        {"kids_school", 800'000},
        {"kids_college", 3'100'000},
        {"kids_count", usual_kids},
        {"kids_apart", usual_kids_apart},
        {"partner_comp", average_partner_pay},
        {"partner_until", 65},
        {"benefit_cut", 3'300},
        {"market_drop", 3'000},
        {"spending", 9'000},
    };
    return amounts;
}

struct PayItems {
    std::string comp;
    std::string pay;
    std::string retirement;
};

Pay pay_from_total(std::vector<LifeValue>& values, const PayItems& items, const PayRules& rules, bool sets_retirement) {
    const Pay pay{.is_given = true, .check = paycheck(Money{find_value(values, items.comp)->value}, rules)};
    put_fallback(values, items.pay, pay.check.take_home.cents);
    if (sets_retirement) {
        put_fallback(values, items.retirement, (pay.check.own_401k + pay.check.match).cents);
    }
    return pay;
}

Pay pay_from_take_home(std::vector<LifeValue>& values, const PayItems& items, const PayRules& rules) {
    constexpr std::int64_t whole = 100'000;
    const LifeValue* take_home = find_value(values, items.pay);
    const Money total = total_for(Money{take_home == nullptr ? 0 : take_home->value}, rules);
    const Pay pay{.is_given = false, .check = paycheck(Money{(total.cents + whole / 2) / whole * whole}, rules)};
    put_fallback(values, items.comp, pay.check.total.cents);
    return pay;
}

class DecisionFiller {
public:
    DecisionFiller(const Life& life, int current_age)
        : base_(amounts_from(life.base)), pay_now_(life.pay), current_age_(current_age) {}

    void fill_all(std::vector<Decision>& decisions) {
        for (Decision& decision : decisions) {
            order_.push_back(&decision);
        }
        std::stable_sort(order_.begin(), order_.end(), [&](const Decision* a, const Decision* b) {
            return std::pair{start(*a), !has_partner(*a)} < std::pair{start(*b), !has_partner(*b)};
        });
        for (Decision* decision : order_) {
            fill(*decision);
            if (decision->is_on) {
                filled_.push_back(decision);
            }
        }
    }

private:
    int start(const Decision& decision) const { return start_age(decision, current_age_); }

    int end(const Decision& decision) const {
        if (sets_pay(decision) && is_job_kind(decision.kind)) {
            return never;
        }
        for (const Decision* other : order_) {
            if (other->is_on && other->name == decision.until_decision) {
                return start(*other);
            }
        }
        return decision.for_years ? start(decision) + *decision.for_years : decision.until_age.value_or(never);
    }

    const Decision* last_with(const Decision& decision, std::string_view item) const {
        const bool skips_kids = yields_to_kids(decision, item);
        const Decision* last = nullptr;
        for (const Decision* other : filled_) {
            const bool is_skipped = skips_kids && other->kind == kinds::have_kids;
            if (has_item(*other, item) && end(*other) >= start(decision) && !is_skipped) {
                last = other;
            }
        }
        return last;
    }

    void fill(Decision& decision) {
        const Template* kind = find_template(decision.kind);
        decision.about = kind == nullptr ? "" : std::string{kind->about};
        if (decision.is_total_worked_out) {
            std::erase_if(decision.effects, [](const LifeValue& value) { return value.item == "comp" && !value.is_typed; });
        }
        add_kid_items(decision);
        add_teacher_items(decision);
        for (LifeValue& change : decision.effects) {
            if (is_basis(change.item)) {
                fill_amount(decision, change);
            }
        }
        for (LifeValue& change : decision.effects) {
            if (!is_basis(change.item)) {
                fill_amount(decision, change);
            }
        }
        const Decision* last_job = last_with(decision, "set:pay");
        const Pay earned = last_job == nullptr ? pay_now_ : last_job->pay.value_or(Pay{});
        fill_pay(decision, kind, earned);
        fill_before(decision, earned);
    }

    static bool is_basis(std::string_view item) { return item == "asset_price" || item == "kids_count" || item == "kids_apart"; }

    void add_kid_items(Decision& decision) const {
        if (decision.kind != kinds::have_kids) {
            return;
        }
        for (const char* item : {"kids_count", "kids_apart"}) {
            if (!has_item(decision, item)) {
                put_fallback(decision.effects, item, 0);
            }
        }
        for (const KidExtra& extra : kid_extras) {
            const std::string item = std::string{set_prefix} + std::string{extra.item};
            if (base_.contains(std::string{extra.item}) && !has_item(decision, item)) {
                put_fallback(decision.effects, item, 0);
            }
        }
    }

    static void add_teacher_items(Decision& decision) {
        for (const char* item : {"pay_steps", "pension"}) {
            if (decision.kind == kinds::teacher && !has_item(decision, item)) {
                put_fallback(decision.effects, item, 0);
            }
        }
    }

    std::int64_t kid_extra(std::string_view target, std::int64_t on_top) const {
        for (const KidExtra& extra : kid_extras) {
            if (target == extra.item) {
                return extra.yearly;
            }
            if (extra.is_in_everything_else && base_.contains(std::string{extra.item})) {
                on_top -= extra.yearly;
            }
        }
        return on_top;
    }

    void fill_amount(const Decision& decision, LifeValue& change) const {
        if (change.has_given_fallback) {
            return;
        }
        change.fallback = change.item == "partner_pay" ? partner_pay_before(decision) : usual_amount(decision, change.item);
        if (!change.is_typed) {
            change.value = change.fallback;
        }
    }

    std::int64_t partner_pay_before(const Decision& decision) const {
        const Decision* job = last_with(decision, "partner_pay");
        const Decision* wedding = last_with(decision, "partner_comp");
        if (job != nullptr && (wedding == nullptr || start(*job) >= start(*wedding))) {
            return effect(*job, "partner_pay");
        }
        return wedding == nullptr ? average_partner_pay : effect(*wedding, "partner_comp");
    }

    bool is_paid(int age) const {
        double pay = amount_of(base_, "pay");
        for (const Decision* other : filled_) {
            if (sets_pay(*other) && start(*other) <= age && age < end(*other)) {
                pay = static_cast<double>(effect(*other, "set:pay"));
            }
        }
        return pay > 0.0;
    }

    double creep_between(int from, int until) const {
        int years = 0;
        for (int age = from; age < until; ++age) {
            years += is_paid(age) ? 1 : 0;
        }
        return grown(rate_of(base_, "creep"), years);
    }

    std::int64_t amount_before(const Decision& decision, const std::string& item) const {
        if (!item.starts_with(set_prefix)) {
            return 0;
        }
        const Decision* last = last_with(decision, item);
        const double amount = last == nullptr ? amount_of(base_, item.substr(set_prefix.size())) : static_cast<double>(effect(*last, item));
        const int since = last == nullptr ? current_age_ : start(*last);
        return std::llround(item.starts_with(set_expense_prefix) ? amount * creep_between(since, start(decision)) : amount);
    }

    std::int64_t with_partner_to_come(const Decision& kids, const std::string& item, std::int64_t before) const {
        if (kids.kind != kinds::have_kids || !item.starts_with(set_expense_prefix) || item == set_rent) {
            return before;
        }
        for (const Decision* other : order_) {
            const bool is_wedding = other->is_on && other->kind == kinds::marry && start(*other) > start(kids);
            if (is_wedding && has_item(*other, item)) {
                const LifeValue* cost = find_value(other->effects, item);
                return cost->is_typed ? cost->value : household_amount(*other, item, before);
            }
        }
        return before;
    }

    std::int64_t usual_amount(const Decision& decision, const std::string& item) const {
        const std::int64_t before = with_partner_to_come(decision, item, amount_before(decision, item));
        if (const std::optional<std::int64_t> chosen = template_amount(decision, item, before)) {
            return *chosen;
        }
        if (item == set_rent && owns_home(decision)) {
            return effect(decision, "asset_price") / home_fees_part;
        }
        if (item == "asset_growth") {
            return std::llround(amount_of(base_, "raise"));
        }
        if (yields_to_kids(decision, item)) {
            return household_amount(decision, item, before);
        }
        const auto usual = usual_amounts().find(item);
        return usual == usual_amounts().end() ? before : usual->second;
    }

    std::optional<std::int64_t> template_amount(const Decision& decision, const std::string& item, std::int64_t before) const {
        const Template* kind = find_template(decision.kind);
        const std::string_view text = kind == nullptr ? std::string_view{} : kind->value(item);
        const std::string target = item.starts_with(set_prefix) ? item.substr(set_prefix.size()) : item;
        const bool is_kids_cost = decision.kind == kinds::have_kids && item.starts_with(set_expense_prefix);
        if (text.empty()) {
            const std::int64_t extra = is_kids_cost ? kid_extra(target, 0) * kids_count(decision) / usual_kids : 0;
            return extra > 0 ? std::optional{before + extra} : std::nullopt;
        }
        const bool is_on_top = text.starts_with('+');
        const std::int64_t amount = parse_value(Unit::Dollars, std::string{text.substr(is_on_top ? 1 : 0)}).value_or(0);
        if (is_on_top) {
            return before + (is_kids_cost ? kid_extra(target, amount) * kids_count(decision) / usual_kids : amount);
        }
        if (item == "set:growth") {
            return std::min(amount, before);
        }
        const std::int64_t fitted = is_kids_cost ? for_family_of(kids_count(decision), target, amount) : amount;
        return kind->is_at_least_now ? std::max(fitted, before) : fitted;
    }

    std::int64_t household_amount(const Decision& decision, const std::string& item, std::int64_t before) const {
        const bool is_shared = decision.kind != kinds::marry || item == set_rent;
        const std::int64_t amount = std::llround(before * (is_shared ? 1.0 : second_adult));
        const bool is_groceries_for_two = decision.kind == kinds::marry && item == "set:expense:Groceries";
        return is_groceries_for_two ? std::max(amount, groceries_for_two) : amount;
    }

    void fill_pay(Decision& decision, const Template* kind, const Pay& earned) const {
        const bool has_total = has_item(decision, "comp");
        decision.is_total_worked_out = !has_total;
        if (!has_total && effect(decision, "set:pay") <= 0) {
            return;
        }
        const LifeValue* take_home = find_value(decision.effects, "set:pay");
        const bool is_open = !has_total && !(take_home != nullptr && take_home->is_typed);
        if (is_open && decision.kind == kinds::change_jobs) {
            put_fallback(decision.effects, "comp", earned.check.total.cents);
            decision.pay = Pay{.is_given = false, .check = earned.check};
            return;
        }
        const std::string usual{kind == nullptr ? std::string_view{} : kind->value("comp")};
        if (is_open && !usual.empty()) {
            put_fallback(decision.effects, "comp", parse_value(Unit::Dollars, usual).value_or(0));
        }
        const PayItems items{"comp", "set:pay", "set:retirement"};
        const PayRules rules = job_rules(decision, pay_rules(base_));
        const bool sets_retirement = kind == nullptr || kind->value("set:retirement").empty();
        decision.pay = effect(decision, "comp") > 0 ? pay_from_total(decision.effects, items, rules, sets_retirement)
                                                    : pay_from_take_home(decision.effects, items, rules);
    }

    void fill_before(Decision& decision, const Pay& earned) const {
        for (LifeValue& change : decision.effects) {
            if (change.item == "comp") {
                change.before = earned.check.total.cents;
            } else if (change.item.starts_with(set_prefix) && !change.item.starts_with(set_expense_prefix)) {
                change.before = amount_before(decision, change.item);
            }
        }
    }

    Amounts base_;
    Pay pay_now_;
    int current_age_;
    std::vector<Decision*> order_;
    std::vector<const Decision*> filled_;
};

}

void fill_base(Life& life, const Holdings& today) {
    const double stocks = std::clamp(today.stocks, 0.0, 1.0);
    life.mix_growth = std::llround((stocks * stock_growth + (1.0 - stocks) * other_growth) * 1'000.0) * 10;
    life.mix_crash = std::llround(stocks * stock_crash * 100.0) * 100;
    const std::pair<const char*, std::int64_t> usual[] = {
        {"end_age", long_life},
        {"growth", life.mix_growth},
        {"tax_drag", 2'000},
        {"raise", 300},
        {"creep", 100},
        {"withdraw_tax", 1'000},
        {"crash", life.mix_crash},
        {"own_401k", 600},
        {"match_401k", 600},
        {"married", 0},
        {"pay", 0},
        {"retirement", today.contributed.cents},
        {"bad_job_years", 3},
        {"bad_partner", 5'000},
        {"bad_job_late", 3},
        {"bad_job_pay", 3'000},
        {"bad_kids_early", 2},
        {"bad_lost_age", life.current_age.value_or(0) + 1},
        {"bad_ai_age", life.current_age.value_or(0) + 5},
        {"bad_ai_pay", 10'000'000},
        {"bad_kids_cost", 5'000},
        {"bad_health_age", life.current_age.value_or(0) + 15},
        {"bad_health_cost", 20'000'000},
        {"good_job_pay", 5'000},
        {"good_partner", 5'000},
        {"good_windfall_age", life.current_age.value_or(0) + 10},
        {"good_windfall", 50'000'000},
        {"plan_b_spending", 2'000},
        {"plan_b_spending_more", 2'000},
        {"plan_b_leave", 0},
        {"act_spend_less", 600'000},
        {"act_spend_more", 600'000},
        {"act_wait_years", 5},
        {"act_less_for_years", 600'000},
        {"act_less_years", 5},
        {"act_more_for_years", 600'000},
        {"act_more_years", 5},
        {"act_buy", 1'000'000},
        {"act_raise", 2'000'000},
        {"act_raise_for_years", 2'000'000},
        {"act_raise_years", 5},
        {"act_401k", 1'000},
        {"act_earn_less", 5'000'000},
        {"act_earn_less_always", 5'000'000},
        {"plan_b_home_early", 2},
        {"plan_b_home_wait", 3},
        {"bad_divorce_share", 5'000},
        {"bad_parent_age", life.current_age.value_or(0) + 25},
        {"bad_parent_cost", 20'000'000},
        {"bad_care_age", 85},
        {"bad_care_years", 3},
        {"bad_care_cost", 13'000'000},
        {"bad_flat_years", 10},
        {"bad_home_cost", 3'000},
        {"good_job_early", 2},
        {"good_side_pay", 3'000'000},
        {"good_side_until", 65},
        {"good_college", 5'000},
        {"good_home_help", 10'000'000},
    };
    for (const auto& [item, value] : usual) {
        const LifeValue* known = find_value(life.base, item);
        if (known == nullptr || (known->is_typed && known->fallback == 0)) {
            put_fallback(life.base, item, value);
        }
    }
    put_fallback(life.base, "bad_growth", find_value(life.base, "growth")->value - 200);
    put_fallback(life.base, "good_growth", find_value(life.base, "growth")->value + 200);
    put_fallback(life.base, "good_inflation", find_value(life.base, "raise")->value - 100);
    put_fallback(life.base, "bad_inflation", find_value(life.base, "raise")->value + 200);
    const std::int64_t creep = find_value(life.base, "creep")->value;
    put_fallback(life.base, "bad_creep", creep + 100);
    put_fallback(life.base, "good_creep", std::max<std::int64_t>(creep - 100, 0));
    const PayRules rules = pay_rules(amounts_from(life.base));
    const PayItems items{"comp", "pay", "retirement"};
    const LifeValue* total = find_value(life.base, items.comp);
    const bool has_total = total != nullptr && total->is_typed && total->value > 0;
    life.pay = has_total ? pay_from_total(life.base, items, rules, true) : pay_from_take_home(life.base, items, rules);
    put_fallback(life.base, "bad_lost_pay", life.pay.check.total.cents / 2);
}

void fill_decisions(Life& life, int current_age) {
    for (Decision& decision : life.decisions) {
        const bool is_settled = decision.is_on && effect(decision, from_savings_item) > 0;
        if (!decision.is_from_age_typed && !is_settled) {
            decision.from_age = decision.from_age_fallback;
        }
    }
    DecisionFiller{life, current_age}.fill_all(life.decisions);
}

}
