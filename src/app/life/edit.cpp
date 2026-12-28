#include "app/life/edit.hpp"

#include "app/life/file.hpp"
#include "app/life/items.hpp"
#include "app/life/kids.hpp"
#include "app/life/templates.hpp"
#include "core/log.hpp"

#include <algorithm>
#include <format>
#include <set>

namespace portfolio::app {

namespace {

using Cells = std::vector<std::string>;
using Result = std::expected<void, std::string>;

struct Change {
    std::string kind;
    std::string name;
    std::string item;
    std::string value;

    bool is_default() const { return kind == "default"; }
    std::string owner() const {
        if (!is_default()) {
            return kind;
        }
        return name.empty() ? "base" : "decision";
    }
};

bool has_decision(const CsvTable& table, const std::string& name) {
    return std::any_of(table.rows.begin(), table.rows.end(),
                       [&](const Cells& cells) { return cells[0] == "decision" && cells[1] == name; });
}

Cells* find_row(CsvTable& table, const std::string& kind, const std::string& name, const std::string& item) {
    for (Cells& cells : table.rows) {
        if (cells[0] == kind && cells[1] == name && cells[2] == item) {
            return &cells;
        }
    }
    return nullptr;
}

void put_row(CsvTable& table, const std::string& kind, const Change& change, const std::string& value) {
    if (Cells* row = find_row(table, kind, change.name, change.item)) {
        (*row)[3] = value;
    } else {
        table.rows.push_back({kind, change.name, change.item, value});
    }
}

void erase_row(CsvTable& table, const std::string& kind, const Change& change) {
    std::erase_if(table.rows, [&](const Cells& cells) { return cells[0] == kind && cells[1] == change.name && cells[2] == change.item; });
}

Result check_end(const CsvTable& table, const Change& change) {
    if (change.value.empty()) {
        return {};
    }
    if (change.item == until_decision_item && (change.value == change.name || !has_decision(table, change.value))) {
        return std::unexpected("that has to end with another decision");
    }
    if (change.item == "for_years" && parse_value(Unit::Age, change.value).value_or(0) < 1) {
        return std::unexpected("that has to last at least a year");
    }
    return {};
}

void erase_other_ends(CsvTable& table, const Change& change) {
    std::erase_if(table.rows, [&](const Cells& cells) {
        return cells[1] == change.name && is_end(cells[2]) && cells[2] != change.item;
    });
}

void clear_value(CsvTable& table, const Change& change) {
    if (change.is_default()) {
        erase_row(table, change.owner(), change);
        erase_row(table, "default", change);
        return;
    }
    const bool is_base = change.owner() == "base";
    const bool stays_listed = is_base ? is_expense(change.item) : !is_timing(change.item);
    if (!stays_listed || find_row(table, "default", change.name, change.item) != nullptr) {
        erase_row(table, change.kind, change);
        return;
    }
    const Cells fallback = {"default", change.name, change.item, is_base ? "0" : ""};
    if (Cells* typed = find_row(table, change.kind, change.name, change.item)) {
        *typed = fallback;
    } else {
        table.rows.push_back(fallback);
    }
}

void share_cost(CsvTable& table, const std::string& cost) {
    const std::string item = std::string{set_prefix} + cost;
    std::vector<std::string> marriages;
    for (const Cells& cells : table.rows) {
        const bool is_marriage = cells[0] == "decision" && cells[2].empty() && (cells[3].empty() ? cells[1] : cells[3]) == kinds::marry;
        if (is_marriage && find_row(table, "default", cells[1], item) == nullptr) {
            marriages.push_back(cells[1]);
        }
    }
    for (const std::string& name : marriages) {
        table.rows.push_back({"default", name, item, ""});
    }
}

bool is_new_cost(CsvTable& table, const Change& change) {
    return change.owner() == "base" && is_expense(change.item) && find_row(table, "base", "", change.item) == nullptr &&
           find_row(table, "default", "", change.item) == nullptr;
}

Result apply(CsvTable& table, const Change& change) {
    const bool is_decision = change.owner() == "decision";
    if (change.kind == "decision" && is_end(change.item) && has_decision(table, change.name)) {
        if (const Result fine = check_end(table, change); !fine) {
            return fine;
        }
        erase_other_ends(table, change);
        if (change.item == until_decision_item) {
            erase_row(table, change.kind, change);
            if (!change.value.empty()) {
                put_row(table, change.kind, change, change.value);
            }
            return {};
        }
    }
    const std::optional<ItemRule> rule = rule_of(change.owner(), change.item);
    if (!rule || is_decision == change.name.empty()) {
        return std::unexpected(std::format("'{}' is not something that can be set", change.item));
    }
    if (is_decision && !has_decision(table, change.name)) {
        return std::unexpected(std::format("there is no decision called '{}'", change.name));
    }
    const bool is_new = is_new_cost(table, change);
    if (change.value.empty()) {
        clear_value(table, change);
        if (is_new && !change.is_default()) {
            share_cost(table, change.item);
        }
        return {};
    }
    const auto value = parse_value(rule->unit, change.value);
    if (!value) {
        return std::unexpected(value.error());
    }
    if (const Result fine = check_range(*rule, *value); !fine) {
        return fine;
    }
    put_row(table, change.kind, change, stored_value(rule->unit, *value));
    if (is_new) {
        share_cost(table, change.item);
    }
    return {};
}

template <typename Edit>
Result edit_life(const std::filesystem::path& data_dir, const std::string& what, const Edit& edit) {
    auto table = read_life(data_dir);
    Result done = table ? edit(*table) : std::unexpected(table.error());
    if (done) {
        done = save_life(data_dir, *table);
    }
    if (done) {
        log(LogLevel::Info, "plan: {}", what);
    } else {
        log(LogLevel::Warning, "plan: could not {}: {}", what, done.error());
    }
    return done;
}

void list_shared_costs(CsvTable& table, const std::string& name) {
    std::set<std::string> costs;
    for (const Cells& cells : table.rows) {
        if (cells[1].empty() && is_expense(cells[2])) {
            costs.insert(std::string{set_prefix} + cells[2]);
        }
    }
    for (const std::string& item : costs) {
        table.rows.push_back({"default", name, item, ""});
    }
}

}

Result set_life(const std::filesystem::path& data_dir, const std::string& kind, const std::string& name, const std::string& item,
                const std::string& value) {
    const std::string what = std::format("{} {} {} of '{}'", value.empty() ? "clear" : "set", kind, item, name);
    return edit_life(data_dir, what, [&](CsvTable& table) { return apply(table, Change{kind, name, item, value}); });
}

Result add_decision(const std::filesystem::path& data_dir, const std::string& template_name, const std::string& name) {
    return edit_life(data_dir, std::format("add '{}'", name), [&](CsvTable& table) -> Result {
        const Template* kind = find_template(template_name);
        if (kind == nullptr) {
            return std::unexpected("there is no such kind of decision");
        }
        if (name.empty() || has_decision(table, name)) {
            return std::unexpected("that needs a name that is not already used");
        }
        table.rows.push_back({"decision", name, "", template_name});
        table.rows.push_back({"decision", name, "on", "1"});
        for (const auto& [item, value] : kind->effects) {
            table.rows.push_back({"default", name, std::string{item}, std::string{is_timing(item) ? value : ""}});
        }
        if (template_name == kinds::marry) {
            list_shared_costs(table, name);
        }
        if (template_name == kinds::have_kids) {
            table.rows.push_back({"decision", name, "for_years", std::to_string(kids_years({}))});
        }
        return {};
    });
}

Result rename_decision(const std::filesystem::path& data_dir, const std::string& from, const std::string& to) {
    return edit_life(data_dir, std::format("rename '{}' to '{}'", from, to), [&](CsvTable& table) -> Result {
        if (from.empty() || to.empty() || has_decision(table, to)) {
            return std::unexpected("that needs a name that is not already used");
        }
        for (Cells& cells : table.rows) {
            if (cells[2] == until_decision_item && cells[3] == from) {
                cells[3] = to;
            }
            if (cells[1] == from) {
                cells[1] = to;
                if (cells[2].empty() && cells[3].empty()) {
                    cells[3] = from;
                }
            }
        }
        return {};
    });
}

Result delete_decision(const std::filesystem::path& data_dir, const std::string& name) {
    return edit_life(data_dir, std::format("delete '{}'", name), [&](CsvTable& table) -> Result {
        if (name.empty()) {
            return std::unexpected("there is no decision without a name");
        }
        std::erase_if(table.rows, [&](const Cells& cells) {
            return cells[1] == name || (cells[2] == until_decision_item && cells[3] == name);
        });
        return {};
    });
}

}
