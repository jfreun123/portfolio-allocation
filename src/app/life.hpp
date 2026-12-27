/*
 * What if: where net worth ends up if nothing changes, and after each decision.
 *
 * Everything is in life.csv, one value a row, so new decisions are data and
 * never code:
 *   kind, name, item, value
 *
 * kind "default" holds what an item falls back to: for life now, figures from
 * YNAB; with a decision's name, what its template or the program chose. A row
 * of kind "base" or "decision" is something typed, and wins. An empty
 * default is worked out each time: the usual figure for that kind of decision,
 * 2% of the price a year for the fees of a home, or else no change from now.
 *
 * kind "base" (no name) is life as it is now:
 *   current_age       empty follows the date of birth; an age here overrides it
 *   end_age           last age shown. Stopping work is a decision like any other
 *   start             starting amount; empty follows today's net worth
 *   growth, tax_drag  yearly growth and the part of it lost to tax, in percent.
 *                     Empty growth follows the mix of stocks and the rest
 *   raise             percent a year that pay, contributions and prices rise
 *   comp              yearly pay before tax, bonus included
 *   own_401k, match_401k
 *                     percent of comp put in a Roth 401(k), by you and by the
 *                     company
 *   married           1 to file taxes jointly
 *   pay, retirement   yearly take-home pay and retirement contributions. When
 *                     comp is given both default to what tax.hpp works out;
 *                     when it is not, comp is worked back from pay
 *   expense:NAME      a yearly cost
 *   creep             percent a year these costs rise beyond prices, in years
 *                     with pay, from now or from the decision that sets them
 *   bad_growth, bad_job_years, bad_partner
 *                     how bad each bet could get: growth, how long the best job
 *                     lasts, and the percent of their pay and savings a partner
 *                     brings
 *   bad_job_late      years later than planned the best job comes
 *   bad_job_pay       percent less than planned the best job pays
 *   bad_kids_early    years sooner than planned the kids come
 *   bad_lost_age, bad_lost_pay
 *                     when the job is lost, and the yearly pay before tax until
 *                     the next job on the path
 *   bad_ai_age, bad_ai_pay
 *                     when AI takes the job for good, and the yearly pay before
 *                     tax from then on
 *   bad_kids_cost     percent more that kids cost: daycare, school and college,
 *                     and what they add to every other cost but housing
 *   bad_health_age, bad_health_cost
 *                     when a health problem comes and what it costs, once
 *   bad_inflation, bad_creep
 *                     what raise and creep turn out to be
 *   bad_divorce_age, bad_divorce_share
 *                     when a marriage ends, and the percent of savings that goes
 *   bad_partner_stops your age when a partner stops working for good
 *   bad_parent_age, bad_parent_cost
 *                     when a parent needs care and what it costs, once
 *   bad_care_age, bad_care_years, bad_care_cost
 *                     when you need care, for how long, and what it costs a year
 *   bad_flat_years    years from now in which investments don't grow
 *   bad_home_cost     percent more than planned a home costs
 *   good_job_pay, good_partner, good_growth, good_inflation
 *                     how well bets could go: percent more the best job pays,
 *                     percent more a partner brings, growth and raise
 *   good_job_early    years sooner than planned the best job comes
 *   good_side_pay, good_side_until
 *                     yearly money after tax from a side business, and until when
 *   good_college      percent less than planned college costs
 *   good_home_help    what family adds toward a home
 *   good_creep        what creep turns out to be
 *   good_windfall_age, good_windfall
 *                     when unplanned money comes, and how much
 *   wrong_BET, right_BET
 *                     1 when that bet is ticked. See bets.hpp
 *   plan_b_spend_less, plan_b_spend_more, plan_b_leave_less, plan_b_skip_home
 *                     1 for each thing to do about the ticked bets: spend less
 *                     or more, leave less behind, not buy a home that is still ahead
 *   plan_b_spending, plan_b_spending_more, plan_b_leave
 *                     percent less or more to spend, housing aside, and what
 *                     to leave behind instead
 *   plan_b_partner_works, plan_b_early_home, plan_b_wait_home,
 *   plan_b_cheaper_home
 *                     1 for a partner who works until plan_b_partner_until, a
 *                     home bought plan_b_home_early years earlier or
 *                     plan_b_home_wait years later, and one that
 *                     costs plan_b_home_price
 *   plan_b_rent       yearly rent for good when the home is skipped. Empty
 *                     keeps the rents already in the plan
 *   act_spend_less, act_spend_more, act_wait_years, act_buy, act_raise, act_401k
 *   act_less_for_years, act_less_years, act_more_for_years, act_more_years
 *   act_raise_for_years, act_raise_years, act_earn_less, act_earn_less_always
 *                     sizes of the actions tried in actions.hpp: a year less or
 *                     more spent for good or for some years, years to wait before spending less, one
 *                     purchase, a raise before tax for good or for some years, what own_401k becomes, and how
 *                     much less this job, or every job, pays before tax
 *   withdraw_tax      percent lost to tax on money taken from retirement
 *                     accounts; early_penalty more is lost before penalty_age
 *   crash             percent lost the year work stops, in the crash bet; empty
 *                     follows the mix, with stocks falling as in 2008
 * Every one of these has a default when it is missing. retirement falls back
 * to what went into retirement accounts over the last year.
 *
 * kind "decision" with an empty item holds the kind of decision in value, and
 * the name stands in for it when that is empty. The rest is a named set of changes that hold from from_age (empty:
 * now) until just before until_age (empty: for good):
 *   on                1 when it is part of the path
 *   comp              pay before tax from then on, treated as above
 *   for_years         in place of until_age: how many years it lasts, so the
 *                     end moves with from_age
 *   until_decision    in place of until_age: the name of the decision that
 *                     ends this one when it starts. For good while that one
 *                     is not on the path
 *                     A job has none of these three. It lasts until the next
 *                     job, or retiring, on the path. A job is a decision that
 *                     sets pay, other than one added as another kind, such as
 *                     kids, or as Something else for a break from work
 *   set:TARGET        the target becomes this amount
 *   add:TARGET        the target changes by this amount
 *   one_off           money in, or below zero out, once at from_age
 *   market_drop       percent everything invested falls, once at from_age
 *   spending          percent of every cost that is still spent, other than
 *                     costs this same decision sets, a mortgage and
 *                     health_until_65, and the kids_ and partner_
 *                     costs
 *   from_savings      start once this much is saved, homes aside, in place of
 *                     from_age. is_waiting when that never happens
 *   health_until_65   a yearly cost that ends when Medicare starts
 *   kids_daycare, kids_school, kids_tuition, kids_college
 *                     yearly costs for each kid: until school_from, then both
 *                     school and tuition until college_from, then for
 *                     college_years
 *   kids_count, kids_apart
 *                     how many kids there are, and the years between one and
 *                     the next, the first being born at from_age. 0 is twins.
 *                     Costs nobody typed follow how many there are
 *   partner_comp      a partner's yearly pay before tax. From then on taxes are
 *                     filed together, whether or not they work. Their 401(k)
 *                     follows own_401k and match_401k
 *   partner_until     your age when they stop working, apart from when you do
 *   partner_savings   what a partner adds to your savings at from_age, or below
 *                     zero what they owe. It goes in with investments that are
 *                     not in retirement accounts
 *   partner_pay       a partner's new yearly pay before tax, while married. It lasts
 *                     until their next change or this decision's partner_until,
 *                     so they can also stop and start again
 *   partner_costs     what a partner adds to spending a year. None by default:
 *                     budgets are for the household
 *   partner_benefit   a partner's Social Security, while married
 *   benefit_cut       percent Social Security is cut by. It lowers what is
 *                     worked out for add:pay and partner_benefit, which
 *                     benefits.hpp bases on the pay each has on the path from
 *                     now until from_age. A spouse gets at least half of the
 *                     other's. An amount typed is used as it is
 *   leave             what has to be left at lasts_to, a home included, for
 *                     earliest. The largest on the path counts. It changes nothing else
 *   asset_price, asset_growth
 *                     something bought outright at from_age, such as a home:
 *                     its price today, and how fast that rises
 *   asset_down, asset_rate
 *                     with a mortgage: the part of the price paid at once
 *                     (empty: all of it) and the yearly rate on the rest,
 *                     repaid in equal monthly payments over mortgage_years.
 *                     Payments do not rise with prices
 *   asset_help        money someone else puts toward it. It pays the part due at
 *                     once first, then lowers the mortgage. Anything beyond
 *                     the price goes to savings
 * where TARGET is pay, retirement, growth or expense:NAME.
 *
 * There is one path. steps[0] is life with no decisions, and each later step
 * adds the next decision that is on, in order of age and then of the file, to
 * the step before. Every set is applied first, the latest decision winning,
 * and then every add. While a home is owned, only a decision that buys one
 * sets expense:Rent / owning, so rent never comes on top of a mortgage.
 * Retire / FI has a budget of its own, but while kids are on the path their
 * decision keeps setting any cost that both set.
 * A partner's decision holds a budget for two. By default each cost is half
 * again what one spends, as the OECD counts a second adult. Budgets for kids
 * and retiring start from it.
 * before is what a set: item, or comp, was the year before its decision starts,
 * with everything earlier on the path counted. Defaults start from it too, so a
 * second new job builds on the first and not on today.
 * stages splits the whole path wherever pay or a cost moves by more than a few
 * percent. budget lists every cost, and source the decisions that set it; it is
 * filled in only for the last step.
 * partner_today is the part of pay_today a partner brings: what they would keep
 * filing alone, and their Social Security. Tax saved by filing together stays
 * with the rest.
 * decisions keeps the order of the file.
 *
 * is_total_worked_out says a job's comp came from its take-home pay, so filling
 * the plan in again works it out again rather than taking it as given.
 *
 * milestones are the ages a decision's kids are born, start school and finish
 * college, up to the age it ends. They explain why a budget moves.
 *
 * mistake is the first age where recheck.hpp, which works the path out a second
 * way, disagrees with steps. It is empty when they agree.
 *
 * risks.as_ticked is the same plan worked out with every ticked bet and every
 * ticked part of Plan B in it, and empty when nothing is ticked.
 *
 * without holds the whole path with one decision left out, for each that is on.
 *
 * Every amount is in today's money and is grown to the year it falls in. A
 * year's invested is pay plus retirement less expenses, and may be below
 * zero. The next year starts with this year's amount grown, plus invested.
 * An amount below zero does not grow; runs_out is the first age it is there.
 *
 * Net worth is held in two parts. Retirement accounts receive the retirement
 * contributions and grow without tax drag; everything else goes through open
 * savings. When those are below zero at the start of a year, retirement
 * accounts are drawn on, losing the tax and penalty above.
 *
 * net_worth leaves out what was bought with asset_price, which is in assets
 * less what is still owed on it. Mortgage payments come out of invested.
 * left_behind is savings and home at lasts_to on this path, in today's money,
 * and empty when the money runs out first. left_in_home is the home's part.
 *
 * earliest is worked out for a decision that sets pay, such as retiring, as if
 * it were on: the first age it could happen with money lasting to lasts_to
 * (long_life or end_age, whichever is later) and
 * the rest of the path unchanged. earliest_leaving_nothing is the same with
 * leave at zero, and is only there when leave is not. It stays between the decisions that set pay
 * before and after it, and is empty when no age works.
 * contributed is the part of invested that goes to retirement accounts.
 * costs_today is everything spent in the year and housing_today the part of it
 * that is rent, or home fees and a mortgage. A down payment is in neither.
 * prices is how much prices have risen since now, for the actual amounts.
 * The figures ending in _today have the yearly raise taken back out.
 *
 * income lists where pay_today comes from, after tax: pay, partner_pay,
 * tax_saved by filing together (below zero when it costs more), interest_saved
 * by deducting mortgage interest, benefit and
 * partner_benefit from Social Security, and extra for anything added on top.
 *
 * set_life with an empty value removes what was typed, which puts an item back
 * on its default and adds the item when it was not there. With kind "default"
 * an empty value removes the item altogether.
 *
 * A cost that is new to the base is also added to every marriage, so the two of
 * you share it there from the start.
 *
 * add_decision fills in a new decision from a template; the templates only
 * choose which changes are listed.
 *
 * life() reads the plan and runs the steps below in order. Each is a header in
 * app/life/ that can be used and tested alone:
 *   items             what a row may hold, its unit and its range
 *   file              life.csv on disk, and a plan from its rows
 *   templates         the kinds of decision
 *   defaults          every amount nobody typed
 *   path              the decisions that are on, and who is active when
 *   social_security, kids, home, teaching
 *                     one kind of cost or income each
 *   timing            when each decision starts and ends
 *   walk              lives a path out year by year
 *   stages            years with the same budget, grouped
 *   retire            the first age work could stop
 *   bets              the plan again with one thing gone wrong
 *   actions           the plan again with one thing done now
 *   replay            the plan again through real markets
 *   plans             saved plans side by side
 *   track             what really happened next to the plan
 * edit.cpp holds the functions that change the file.
 */
#pragma once

#include "app/tax.hpp"
#include "core/csv.hpp"
#include "core/money.hpp"

#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace portfolio::app {

inline constexpr int mortgage_years = 30;
inline constexpr double deductible_debt = 750'000;
inline constexpr int medicare_age = 65;
inline constexpr int penalty_age = 60;
inline constexpr double early_penalty = 0.10;
inline constexpr int long_life = 95;
inline constexpr double stock_growth = 0.075;
inline constexpr double other_growth = 0.04;
inline constexpr int most_spending_rise = 300;
inline constexpr double stock_crash = 0.37;
inline constexpr int usual_kids = 2;
inline constexpr int usual_kids_apart = 2;
inline constexpr int school_from = 4;
inline constexpr int college_from = 18;
inline constexpr int college_years = 4;
inline constexpr double cost_of_selling = 0.08;
inline constexpr double home_gain_tax = 0.30;
inline constexpr double untaxed_gain_alone = 250'000;
inline constexpr double untaxed_gain_married = 500'000;

struct Holdings {
    Money net_worth;
    Money retirement;
    double stocks = 1.0;
    Money contributed;
};

struct LifeValue {
    std::string item;
    std::int64_t value = 0;
    std::int64_t fallback = 0;
    bool is_typed = true;
    bool has_given_fallback = false;
    std::optional<std::int64_t> before = std::nullopt;
};

struct Pay {
    bool is_given = false;
    Paycheck check;
};

struct Milestone {
    int age = 0;
    std::string text;
};

struct Decision {
    std::string name;
    std::string kind;
    std::string about;
    bool is_on = false;
    std::optional<int> from_age;
    std::optional<int> from_age_fallback;
    bool is_from_age_typed = false;
    std::optional<int> until_age;
    std::optional<int> for_years;
    std::string until_decision;
    bool is_job = false;
    bool is_waiting = false;
    bool is_total_worked_out = false;
    std::vector<LifeValue> effects;
    std::optional<Pay> pay;
    std::optional<Partner> partner;
    std::optional<int> earliest;
    std::optional<int> earliest_leaving_nothing;
    std::optional<int> pension_from;
    int years_before = 0;
    std::vector<Milestone> milestones;
    std::string warning;
};

struct Shortfall {
    int first_age = 0;
    int last_age = 0;
    Money worst;
};

struct BudgetLine {
    std::string item;
    Money amount;
    std::string source;
};

struct LifeYear {
    int age = 0;
    Money invested;
    Money net_worth;
    Money assets;
    Money invested_today;
    Money net_worth_today;
    Money assets_today;
    Money contributed;
    Money contributed_today;
    Money pay_today;
    Money housing_today;
    Money costs_today;
    Money partner_today;
    double prices = 1.0;
    std::vector<BudgetLine> budget;
    std::vector<BudgetLine> income;
};

struct Stage {
    int first_age = 0;
    int last_age = 0;
    Money own_pay;
    Money partner_pay;
    Money contributed;
    std::vector<BudgetLine> budget;
    std::vector<BudgetLine> income;
};

struct Flow {
    int age = 0;
    double kept = 1.0;
    double at_once = 0.0;
    double growth = 0.0;
    double invested = 0.0;
    double saved = 0.0;
};

struct LifeStep {
    std::string decision;
    std::optional<int> runs_out;
    std::vector<LifeYear> years;
    std::vector<Flow> flows;
};

struct Outcome {
    std::optional<int> runs_out;
    std::optional<int> earliest;
};

struct Standing {
    bool is_moot = false;
    std::string blocked_by;
    std::string opposite;
};

struct Setback {
    std::string bet;
    std::string decision;
    std::string next;
    int age = 0;
    bool is_ticked = false;
    bool is_good = false;
    Money amount;
    Outcome alone;
    Standing standing;
};

struct Fix {
    std::string item;
    Outcome alone;
    Standing standing;
};

struct Action {
    std::string item;
    std::string until;
    std::optional<int> months;
    Money saved;
    bool could_stop = false;
    bool can_stop = false;
};

struct ReplayStart {
    int year = 0;
    std::optional<int> runs_out;
};

struct Replay {
    int age = 0;
    std::optional<int> safe_age;
    std::vector<ReplayStart> starts;
};

struct PayFrom {
    int age = 0;
    Money total;
};

struct Story {
    std::vector<PayFrom> pay;
    std::optional<int> married;
    Money partner_pay;
    std::optional<int> partner_until;
    std::optional<int> first_kid;
    std::int64_t growth = 0;
    std::int64_t raise = 0;
};

struct Life;

struct Risks {
    std::vector<Setback> setbacks;
    std::vector<Fix> fixes;
    Outcome together;
    Outcome with_plan_b;
    std::optional<int> room;
    Story story;
    std::shared_ptr<Life> as_ticked;
};

struct Life {
    std::optional<int> current_age;
    int lasts_to = long_life;
    std::optional<Money> left_behind;
    Money left_in_home;
    std::int64_t mix_growth = 0;
    std::int64_t mix_crash = 0;
    Pay pay;
    std::vector<LifeValue> base;
    std::vector<Decision> decisions;
    std::vector<LifeStep> steps;
    std::vector<LifeStep> without;
    std::vector<Stage> stages;
    Risks risks;
    std::vector<Action> actions;
    std::optional<Replay> replay;
    std::optional<Shortfall> shortfall;
    std::optional<int> mistake;
};

std::expected<Life, std::string> life_of(const CsvTable& table, const Holdings& today, std::optional<int> age_from_birth);
std::expected<Life, std::string> life(const std::filesystem::path& data_dir, const Holdings& today,
                                      std::optional<int> age_from_birth);
std::expected<void, std::string> set_life(const std::filesystem::path& data_dir, const std::string& kind,
                                          const std::string& name, const std::string& item, const std::string& value);
std::vector<std::string> decision_templates();
std::expected<void, std::string> add_decision(const std::filesystem::path& data_dir, const std::string& template_name,
                                              const std::string& name);
std::expected<void, std::string> rename_decision(const std::filesystem::path& data_dir, const std::string& from,
                                                 const std::string& to);
std::expected<void, std::string> delete_decision(const std::filesystem::path& data_dir, const std::string& name);

}
