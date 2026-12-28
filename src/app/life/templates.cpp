#include "app/life/templates.hpp"

#include "app/life/life.hpp"

#include <algorithm>

namespace portfolio::app {

const std::vector<Template>& templates() {
    static const std::vector<Template> all = {
        {kinds::change_jobs, "", {{"set:pay", ""}, {"set:retirement", ""}}},
        {kinds::teacher,
         "A New York City teacher's first-year pay with a master's. It rises with experience, by the "
         "union's schedule from September 2026. It stays level after 22 years. 6% of it goes into the pension, about what teachers pay. The "
         "pension is Tier 6: a sixtieth of your last three years' pay for each year you teach, or 35% for 20 years and 2% for each one after. "
         "It takes five years to earn one. It starts at 63, or as soon as you stop if you're 58 or older with 30 years. New York doesn't tax it.",
         {{"comp", "80166"}, {"set:pay", ""}, {"set:retirement", "0"}}},
        {kinds::retire,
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
        {kinds::marry,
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
        {kinds::have_kids,
         "Priced for Brooklyn. With two kids: a three-bedroom rental, a moderate food budget and a family health plan. "
         "Each kid more or fewer moves rent by $1,200 a month and food by $333, and the rest by a rough guess. Daycare is what a Brooklyn center charges, and public pre-K starts at 4. "
         "After-school and camps is a rough guess: half that, or less, with city programs. The School and "
         "College menus fill in a yearly cost for each kid, before any aid. Tutoring is two hours a week at $75. "
         "Religious is the average for Catholic schools in New York. Private is a well-known Brooklyn or Manhattan "
         "school. College is the national average with housing and food. "
         "Their clothes, sports, lessons, toys and haircuts come on top of your own. Together they are what "
         "higher-income families in the urban Northeast spend, from the USDA, at today's prices. Getting around, gifts, "
         "subscriptions and life insurance go up by a rough guess. A car is not "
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
        {kinds::social_security,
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

std::string_view Template::value(std::string_view item) const {
    for (const auto& [known, usual] : effects) {
        if (known == item) {
            return usual;
        }
    }
    return {};
}

const Template* find_template(std::string_view name) {
    const auto found = std::find_if(templates().begin(), templates().end(),
                                    [&](const Template& entry) { return entry.name == name; });
    return found == templates().end() ? nullptr : &*found;
}

bool is_job_kind(std::string_view kind) {
    return find_template(kind) == nullptr || kind == kinds::change_jobs || kind == kinds::teacher || kind == kinds::retire;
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

}
