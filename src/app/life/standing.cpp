#include "app/life/standing.hpp"

#include <algorithm>
#include <future>

namespace portfolio::app {

namespace {

constexpr std::pair<std::string_view, std::string_view> opposites[] = {
    {"wrong_creep", "right_creep_less"},      {"wrong_growth", "right_growth_more"}, {"wrong_inflation", "right_inflation_less"},
    {"wrong_partner", "right_partner_more"},  {"wrong_job_less", "right_job_more"},  {"wrong_job_late", "right_job_early"},
    {"plan_b_spend_less", "plan_b_spend_more"}, {"plan_b_early_home", "plan_b_wait_home"},
};

class Standings {
public:
    Standings(const std::vector<std::string>& items, const std::function<Trace(const Ticks&)>& trace_of) : items_(items), trace_of_(trace_of) {}

    bool changes_anything(Ticks ticks, std::size_t place) const {
        ticks[place] = false;
        const Trace without = trace_of_(ticks);
        ticks[place] = true;
        return trace_of_(ticks) != without;
    }

    Standing standing_of(std::size_t place, Ticks ticks) const {
        Standing standing;
        if (const std::optional<std::size_t> opposite = opposite_of(place)) {
            standing.opposite = items_[*opposite];
            ticks[*opposite] = ticks[*opposite] && ticks[place];
        }
        standing.is_moot = !changes_anything(ticks, place);
        if (!standing.is_moot) {
            return standing;
        }
        const Ticks none(ticks.size(), false);
        const bool works_alone = changes_anything(none, place);
        for (std::size_t other = 0; other < ticks.size(); ++other) {
            if (!ticks[other] || other == place) {
                continue;
            }
            Ticks freed = ticks;
            freed[other] = false;
            Ticks only = none;
            only[other] = true;
            if (changes_anything(freed, place) || (works_alone && !changes_anything(only, place))) {
                standing.blocked_by = items_[other];
                break;
            }
        }
        return standing;
    }

private:
    std::optional<std::size_t> opposite_of(std::size_t place) const {
        const auto found = std::find(items_.begin(), items_.end(), app::opposite_of(items_[place]));
        return found == items_.end() ? std::nullopt : std::optional{static_cast<std::size_t>(found - items_.begin())};
    }

    const std::vector<std::string>& items_;
    const std::function<Trace(const Ticks&)>& trace_of_;
};

}

std::string_view opposite_of(std::string_view item) {
    for (const auto& [one, other] : opposites) {
        if (item == one || item == other) {
            return item == one ? other : one;
        }
    }
    return {};
}

std::vector<Standing> find_standings(const std::vector<std::string>& items, Ticks ticks, const std::function<Trace(const Ticks&)>& trace_of) {
    const Standings standings{items, trace_of};
    const Ticks chosen = ticks;
    for (std::size_t i = 0; i < items.size(); ++i) {
        ticks[i] = chosen[i] && standings.changes_anything(ticks, i);
    }
    std::vector<std::future<Standing>> working;
    for (std::size_t i = 0; i < items.size(); ++i) {
        working.push_back(std::async(std::launch::async, [&, i, others = ticks]() mutable {
            others[i] = chosen[i];
            return standings.standing_of(i, others);
        }));
    }
    std::vector<Standing> found;
    for (std::size_t i = 0; i < items.size(); ++i) {
        found.push_back(working[i].get());
        found[i].is_moot = chosen[i] ? !ticks[i] : found[i].is_moot;
    }
    return found;
}

}
