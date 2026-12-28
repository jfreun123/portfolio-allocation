#include "app/life/replay.hpp"

#include "app/life/retire.hpp"
#include "app/life/timing.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace portfolio::app {

namespace {

constexpr MarketYear market_years[] = {
    {0.4381, 0.0084, -0.0116}, {-0.0830, 0.0420, 0.0058}, {-0.2512, 0.0454, -0.0640},
    {-0.4384, -0.0256, -0.0932}, {-0.0864, 0.0879, -0.1027}, {0.4998, 0.0186, 0.0076},
    {-0.0119, 0.0796, 0.0152}, {0.4674, 0.0447, 0.0299}, {0.3194, 0.0502, 0.0145},
    {-0.3534, 0.0138, 0.0286}, {0.2928, 0.0421, -0.0278}, {-0.0110, 0.0441, 0.0000},
    {-0.1067, 0.0540, 0.0071}, {-0.1277, -0.0202, 0.0993}, {0.1917, 0.0229, 0.0903},
    {0.2506, 0.0249, 0.0296}, {0.1903, 0.0258, 0.0230}, {0.3582, 0.0380, 0.0225},
    {-0.0843, 0.0313, 0.1813}, {0.0520, 0.0092, 0.0884}, {0.0570, 0.0195, 0.0299},
    {0.1830, 0.0466, -0.0207}, {0.3081, 0.0043, 0.0593}, {0.2368, -0.0030, 0.0600},
    {0.1815, 0.0227, 0.0075}, {-0.0121, 0.0414, 0.0075}, {0.5256, 0.0329, -0.0074},
    {0.3260, -0.0134, 0.0037}, {0.0744, -0.0226, 0.0299}, {-0.1046, 0.0680, 0.0290},
    {0.4372, -0.0210, 0.0176}, {0.1206, -0.0265, 0.0173}, {0.0034, 0.1164, 0.0136},
    {0.2664, 0.0206, 0.0067}, {-0.0881, 0.0569, 0.0133}, {0.2261, 0.0168, 0.0164},
    {0.1642, 0.0373, 0.0097}, {0.1240, 0.0072, 0.0192}, {-0.0997, 0.0291, 0.0346},
    {0.2380, -0.0158, 0.0304}, {0.1081, 0.0327, 0.0472}, {-0.0824, -0.0501, 0.0620},
    {0.0356, 0.1675, 0.0557}, {0.1422, 0.0979, 0.0327}, {0.1876, 0.0282, 0.0341},
    {-0.1431, 0.0366, 0.0871}, {-0.2590, 0.0199, 0.1234}, {0.3700, 0.0361, 0.0694},
    {0.2383, 0.1598, 0.0486}, {-0.0698, 0.0129, 0.0670}, {0.0651, -0.0078, 0.0902},
    {0.1852, 0.0067, 0.1329}, {0.3174, -0.0299, 0.1252}, {-0.0470, 0.0820, 0.0892},
    {0.2042, 0.3281, 0.0383}, {0.2234, 0.0320, 0.0379}, {0.0615, 0.1373, 0.0395},
    {0.3124, 0.2571, 0.0380}, {0.1849, 0.2428, 0.0110}, {0.0581, -0.0496, 0.0443},
    {0.1654, 0.0822, 0.0442}, {0.3148, 0.1769, 0.0465}, {-0.0306, 0.0624, 0.0611},
    {0.3023, 0.1500, 0.0306}, {0.0749, 0.0936, 0.0290}, {0.0997, 0.1421, 0.0275},
    {0.0133, -0.0804, 0.0267}, {0.3720, 0.2348, 0.0254}, {0.2268, 0.0143, 0.0332},
    {0.3310, 0.0994, 0.0170}, {0.2834, 0.1492, 0.0161}, {0.2089, -0.0825, 0.0268},
    {-0.0903, 0.1666, 0.0339}, {-0.1185, 0.0557, 0.0155}, {-0.2197, 0.1512, 0.0238},
    {0.2836, 0.0038, 0.0188}, {0.1074, 0.0449, 0.0326}, {0.0483, 0.0287, 0.0342},
    {0.1561, 0.0196, 0.0254}, {0.0548, 0.1021, 0.0408}, {-0.3655, 0.2010, 0.0009},
    {0.2594, -0.1112, 0.0272}, {0.1482, 0.0846, 0.0150}, {0.0210, 0.1604, 0.0296},
    {0.1589, 0.0297, 0.0174}, {0.3215, -0.0910, 0.0150}, {0.1352, 0.1075, 0.0076},
    {0.0138, 0.0128, 0.0073}, {0.1177, 0.0069, 0.0207}, {0.2161, 0.0280, 0.0211},
    {-0.0423, -0.0002, 0.0191}, {0.3121, 0.0964, 0.0229}, {0.1802, 0.1133, 0.0136},
    {0.2847, -0.0442, 0.0704}, {-0.1804, -0.1783, 0.0645}, {0.2606, 0.0388, 0.0335},
    {0.2488, -0.0164, 0.0289}, {0.1772, 0.0780, 0.0274},
};

constexpr int starts = static_cast<int>(std::size(market_years));

class Replayed {
public:
    Replayed(const Path& path, Savings start, int age)
        : rules_(path), start_(start), now_(path.current_age), age_(age), inflation_(rate_of(path.base, "raise")), flows_(walk_with_benefits(path, start).flows) {
        const auto first = std::find_if(flows_.begin(), flows_.end(), [&](const Flow& flow) { return flow.age == age; });
        ups_ = market_ups_and_downs(first == flows_.end() ? other_growth : first->growth);
    }

    std::optional<int> runs_out(int first) const {
        Savings savings = start_;
        for (const Flow& flow : flows_) {
            rules_.open_year(savings, flow);
            if (has_run_out(savings)) {
                return flow.age;
            }
            rules_.close_year(savings, flow, growth(flow, first));
        }
        return std::nullopt;
    }

    std::vector<ReplayYear> years(int first) const {
        std::vector<ReplayYear> found;
        Savings savings = start_;
        Savings planned = start_;
        bool is_broke = false;
        for (const Flow& flow : flows_) {
            const double prices = std::pow(1.0 + inflation_, flow.age - now_);
            const double later_prices = prices * (1.0 + inflation_);
            const double grown = growth(flow, first);
            ReplayYear row{.age = flow.age, .year = first_market_year + place(flow, first), .growth = (1.0 + grown) / (1.0 + inflation_) - 1.0};
            if (is_replayed(flow, first)) {
                row.market = market_years[place(flow, first)];
            }
            row.opened = today(savings.total() / prices);
            rules_.open_year(savings, flow);
            is_broke = is_broke || has_run_out(savings);
            row.is_broke = is_broke;
            row.made = today(savings.total() / prices * row.growth);
            rules_.close_year(savings, flow, grown);
            row.closed = today(savings.total() / later_prices);
            row.moved = row.closed - row.opened - row.made;
            rules_.open_year(planned, flow);
            rules_.close_year(planned, flow, flow.growth);
            row.planned = today(planned.total() / later_prices);
            if (flow.age >= age_) {
                found.push_back(row);
            }
        }
        return found;
    }

private:
    static Money today(double cents) { return Money{std::llround(cents)}; }
    int place(const Flow& flow, int first) const { return first + flow.age - age_; }
    bool is_replayed(const Flow& flow, int first) const { return flow.age >= age_ && place(flow, first) < starts; }

    double growth(const Flow& flow, int first) const {
        const double up = is_replayed(flow, first) ? ups_[static_cast<std::size_t>(place(flow, first))] : 1.0;
        return (1.0 + flow.growth) * up - 1.0;
    }

    SavingsRules rules_;
    Savings start_;
    int now_ = 0;
    int age_ = 0;
    double inflation_ = 0.0;
    std::vector<Flow> flows_;
    std::vector<double> ups_;
};

bool is_safe(const Path& path, Savings start, int age) {
    constexpr int most_failed = starts * (100 - safe_percent) / 100;
    const Replayed replayed{path, start, age};
    int failed = 0;
    for (int first = 0; first < starts && failed <= most_failed; ++first) {
        failed += replayed.runs_out(first) ? 1 : 0;
    }
    return failed <= most_failed;
}

}

std::vector<double> market_ups_and_downs(double planned_growth) {
    const double in_stocks = std::clamp((planned_growth - other_growth) / (stock_growth - other_growth), 0.0, 1.0);
    std::vector<double> real;
    double logs = 0.0;
    for (const MarketYear& year : market_years) {
        const double earned = in_stocks * year.stocks + (1.0 - in_stocks) * year.bonds;
        real.push_back((1.0 + earned) / (1.0 + year.inflation));
        logs += std::log(real.back());
    }
    const double usual = std::exp(logs / starts);
    for (double& year : real) {
        year /= usual;
    }
    return real;
}

std::optional<Replay> replay(Life life, Holdings today) {
    const std::optional<std::size_t> stop = life.current_age ? last_stop(life) : std::nullopt;
    if (!stop) {
        return std::nullopt;
    }
    const Savings start = savings_today(today, life);
    Path path = lay_out(life);
    path.base["end_age"] = life.lasts_to;
    Replay found{.age = path.start(life.decisions[*stop])};
    const Replayed replayed{path, start, found.age};
    for (int first = 0; first < starts; ++first) {
        found.starts.push_back({first_market_year + first, replayed.runs_out(first)});
    }
    found.safe_age = earliest_age(std::move(life), *stop, start, is_safe);
    return found;
}

std::vector<ReplayYear> replay_years(Life life, const Holdings& today, int first_year) {
    const std::optional<std::size_t> stop = life.current_age ? last_stop(life) : std::nullopt;
    const int first = first_year - first_market_year;
    if (!stop || first < 0 || first >= starts) {
        return {};
    }
    Path path = lay_out(life);
    path.base["end_age"] = life.lasts_to;
    return Replayed{path, savings_today(today, life), path.start(life.decisions[*stop])}.years(first);
}

}
