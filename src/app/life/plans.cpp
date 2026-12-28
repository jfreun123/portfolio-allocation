#include "app/life/plans.hpp"

#include "app/life/file.hpp"
#include "app/life/items.hpp"
#include "app/life/replay.hpp"
#include "app/life/retire.hpp"
#include "app/life/timing.hpp"
#include "app/life/work_out.hpp"

#include <algorithm>
#include <format>
#include <future>
#include <map>
#include <system_error>
#include <utility>

namespace portfolio::app {

namespace {

namespace fs = std::filesystem;
using Result = std::expected<void, std::string>;
using Key = std::pair<std::string, std::string>;

constexpr std::size_t longest_name = 60;
constexpr int compared_age = 60;

std::expected<fs::path, std::string> file_of(const fs::path& data_dir, const std::string& name) {
    const bool is_plain = name.find_first_of("/\\:\n\r") == std::string::npos && !name.starts_with('.');
    if (name.empty() || name.size() > longest_name || !is_plain) {
        return std::unexpected(std::format("a plan's name has to be 1 to {} letters, without / \\ : or a dot at the start", longest_name));
    }
    return data_dir / "plans" / (name + ".csv");
}

Result copy_over(const fs::path& from, const fs::path& to) {
    std::error_code error;
    fs::create_directories(to.parent_path(), error);
    fs::path pending = to;
    pending += ".pending";
    if (!error) {
        fs::copy_file(from, pending, fs::copy_options::overwrite_existing, error);
    }
    if (!error) {
        fs::rename(pending, to, error);
    }
    return error ? Result{std::unexpected(std::format("cannot save the plan: {}", error.message()))} : Result{};
}

std::vector<std::string> saved_names(const fs::path& data_dir) {
    std::vector<std::string> names;
    std::error_code error;
    for (const fs::directory_entry& entry : fs::directory_iterator{data_dir / "plans", error}) {
        if (entry.is_regular_file() && entry.path().extension() == ".csv") {
            names.push_back(entry.path().stem().string());
        }
    }
    std::sort(names.begin(), names.end());
    return names;
}

bool is_size_of_a_try(std::string_view item) {
    return item.starts_with("act_") || item.starts_with("bad_") || item.starts_with("good_") || item.starts_with("plan_b_");
}

bool is_ticking(std::string_view item) {
    const std::optional<ItemRule> rule = rule_of("base", item);
    return rule && rule->unit == Unit::Switch && item != "married";
}

struct Choices {
    std::map<Key, std::int64_t> all;
    std::map<Key, bool> chosen;
};

void add_choice(Choices& choices, Key key, std::int64_t value, bool is_chosen) {
    choices.chosen[key] = is_chosen;
    choices.all[std::move(key)] = value;
}

Choices choices_in(const Life& life) {
    Choices found;
    for (const LifeValue& value : life.base) {
        if (is_ticking(value.item) || !is_size_of_a_try(value.item)) {
            add_choice(found, {"", value.item}, value.value, value.is_typed || value.has_given_fallback);
        }
    }
    for (const Decision& decision : life.decisions) {
        add_choice(found, {decision.name, "on"}, decision.is_on ? 1 : 0, true);
        if (!decision.is_on) {
            continue;
        }
        add_choice(found, {decision.name, "from_age"}, decision.from_age.value_or(0), decision.is_from_age_typed);
        for (const LifeValue& value : decision.effects) {
            add_choice(found, {decision.name, value.item}, value.value, value.is_typed || value.has_given_fallback);
        }
    }
    return found;
}

std::vector<PlanChange> changes_between(const Life& now, const Life& there) {
    const Choices ours = choices_in(now);
    const Choices theirs = choices_in(there);
    std::map<Key, bool> chosen = ours.chosen;
    for (const auto& [key, is_chosen] : theirs.chosen) {
        chosen[key] = chosen[key] || is_chosen;
    }
    const auto value_in = [](const Choices& choices, const Key& key) {
        const auto found = choices.all.find(key);
        return found == choices.all.end() ? 0 : found->second;
    };
    std::vector<PlanChange> changes;
    for (const auto& [key, is_chosen] : chosen) {
        const auto& [decision, item] = key;
        const Key switched{decision, "on"};
        const bool is_on_in_both = decision.empty() || (value_in(ours, switched) != 0 && value_in(theirs, switched) != 0);
        const std::int64_t before = value_in(ours, key);
        const std::int64_t after = value_in(theirs, key);
        if (is_chosen && before != after && (item == "on" || is_on_in_both)) {
            changes.push_back({decision, item, before, after});
        }
    }
    return changes;
}

struct Worked {
    PlanSummary summary;
    Life life;
};

Worked summed_up(std::string name, const CsvTable& table, const Holdings& today, std::optional<int> age_from_birth) {
    Worked worked{.summary = {.name = std::move(name)}};
    std::expected<Life, std::string> found = life_of(table, today, age_from_birth);
    PlanSummary& summary = worked.summary;
    if (!found) {
        summary.problem = found.error();
        return worked;
    }
    worked.life = std::move(*found);
    const Life& life = worked.life;
    const bool is_ticked = life.risks.as_ticked != nullptr;
    const Life& shown = is_ticked ? *life.risks.as_ticked : life;
    for (const LifeValue& value : life.base) {
        summary.ticked += is_ticking(value.item) && value.value != 0 ? 1 : 0;
    }
    if (shown.steps.empty() || shown.steps.back().years.empty()) {
        return worked;
    }
    summary.outcome = life.risks.with_plan_b;
    const std::optional<Replay> replayed = is_ticked ? replay(shown, today) : life.replay;
    summary.safe_age = replayed ? replayed->safe_age : std::nullopt;
    const std::optional<std::size_t> stop = last_stop(shown);
    summary.stops = stop ? std::optional{start_age(shown.decisions[*stop], *shown.current_age)} : std::nullopt;
    const std::vector<LifeYear>& years = shown.steps.back().years;
    for (const LifeYear& year : years) {
        if (year.age == compared_age) {
            summary.at_sixty = year.net_worth_today;
        }
        if (year.age == summary.stops) {
            summary.spent_after = year.costs_today;
        }
    }
    summary.at_end = years.back().net_worth_today;
    summary.home_at_end = years.back().assets_today;
    summary.last_age = years.back().age;
    return worked;
}

}

std::expected<std::vector<PlanSummary>, std::string> compare_plans(const fs::path& data_dir, const Holdings& today,
                                                                   std::optional<int> age_from_birth) {
    const auto table = read_life(data_dir);
    if (!table) {
        return std::unexpected(table.error());
    }
    std::vector<std::future<Worked>> work;
    work.push_back(std::async(std::launch::async, summed_up, "", *table, today, age_from_birth));
    for (const std::string& name : saved_names(data_dir)) {
        const auto saved = read_life_file(data_dir / "plans" / (name + ".csv"));
        if (!saved) {
            return std::unexpected(saved.error());
        }
        work.push_back(std::async(std::launch::async, summed_up, name, *saved, today, age_from_birth));
    }
    const Worked now = work.front().get();
    std::vector<PlanSummary> plans = {now.summary};
    for (std::size_t i = 1; i < work.size(); ++i) {
        Worked saved = work[i].get();
        if (saved.summary.problem.empty() && now.summary.problem.empty()) {
            saved.summary.changes = changes_between(now.life, saved.life);
        }
        plans.push_back(std::move(saved.summary));
    }
    return plans;
}

Result save_plan(const fs::path& data_dir, const std::string& name) {
    const auto path = file_of(data_dir, name);
    return path ? copy_over(data_dir / "life.csv", *path) : Result{std::unexpected(path.error())};
}

Result use_plan(const fs::path& data_dir, const std::string& name) {
    const auto path = file_of(data_dir, name);
    if (!path) {
        return std::unexpected(path.error());
    }
    const auto saved = read_life_file(*path);
    if (!saved || !fs::exists(*path)) {
        return std::unexpected(saved ? std::format("there is no plan called “{}”", name) : saved.error());
    }
    if (const auto readable = read_plan(*saved); !readable) {
        return std::unexpected(readable.error());
    }
    if (const Result kept = save_plan(data_dir, std::string{replaced_plan}); !kept) {
        return kept;
    }
    return save_life(data_dir, *saved);
}

Result delete_plan(const fs::path& data_dir, const std::string& name) {
    const auto path = file_of(data_dir, name);
    if (!path) {
        return std::unexpected(path.error());
    }
    std::error_code error;
    if (!fs::remove(*path, error) || error) {
        return std::unexpected(std::format("cannot delete the plan “{}”", name));
    }
    return {};
}

}
