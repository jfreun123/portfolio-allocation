#include "app/life/file.hpp"

#include "app/life/items.hpp"
#include "app/life/path.hpp"

#include <format>
#include <system_error>

namespace portfolio::app {

namespace {

struct Row {
    std::string kind;
    std::string name;
    std::string item;
    std::string text;
    bool is_typed = true;
};

Row row_from(const std::vector<std::string>& cells) {
    Row row{cells[0], cells[1], cells[2], cells[3]};
    if (row.kind == "default") {
        row.is_typed = false;
        row.kind = row.name.empty() ? "base" : "decision";
    }
    return row;
}

Decision& find_or_add(std::vector<Decision>& decisions, const std::string& name) {
    for (Decision& decision : decisions) {
        if (decision.name == name) {
            return decision;
        }
    }
    return decisions.emplace_back(Decision{.name = name});
}

void put(std::vector<LifeValue>& values, const Row& row, std::int64_t value) {
    if (row.is_typed) {
        put_typed(values, row.item, value);
        return;
    }
    put_fallback(values, row.item, value);
    for (LifeValue& entry : values) {
        if (entry.item == row.item) {
            entry.has_given_fallback = !row.text.empty();
        }
    }
}

void put_timing(Decision& decision, const Row& row, std::int64_t value) {
    const int years = static_cast<int>(value);
    if (row.item == "on") {
        decision.is_on = value != 0;
    } else if (row.item == "until_age") {
        decision.until_age = years;
    } else if (row.item == "for_years") {
        decision.for_years = years;
    } else if (row.is_typed) {
        decision.from_age = years;
        decision.is_from_age_typed = true;
    } else {
        decision.from_age_fallback = years;
    }
}

std::expected<void, std::string> add_row(Life& life, const Row& row) {
    Decision* decision = row.kind == "decision" ? &find_or_add(life.decisions, row.name) : nullptr;
    if (decision != nullptr && row.item.empty()) {
        decision->kind = row.text.empty() ? row.name : row.text;
        return {};
    }
    if (decision != nullptr && row.item == until_decision_item) {
        decision->until_decision = row.text;
        return {};
    }
    const std::optional<ItemRule> rule = rule_of(row.kind, row.item);
    if (!rule) {
        return std::unexpected(std::format("life.csv: '{}' is not something a {} can have", row.item, row.kind));
    }
    std::int64_t value = 0;
    if (row.is_typed || !row.text.empty()) {
        const auto parsed = parse_value(rule->unit, row.text);
        if (!parsed) {
            return std::unexpected(std::format("life.csv, {} {}: {}", row.name, row.item, parsed.error()));
        }
        value = *parsed;
    }
    if (decision == nullptr) {
        put(life.base, row, value);
    } else if (is_timing(row.item)) {
        put_timing(*decision, row, value);
    } else {
        put(decision->effects, row, value);
    }
    return {};
}

}

std::expected<CsvTable, std::string> read_life(const std::filesystem::path& data_dir) {
    return read_life_file(data_dir / "life.csv");
}

std::expected<CsvTable, std::string> read_life_file(const std::filesystem::path& path) {
    const std::vector<std::string> header = {"kind", "name", "item", "value"};
    if (!std::filesystem::exists(path)) {
        return CsvTable{header, {}};
    }
    auto table = read_csv(path);
    if (table && table->header != header) {
        return std::unexpected(std::format("{} does not have the expected columns", path.filename().string()));
    }
    return table;
}

std::expected<void, std::string> save_life(const std::filesystem::path& data_dir, const CsvTable& table) {
    const std::filesystem::path pending = data_dir / "life.pending";
    if (const auto written = write_csv(pending, table); !written) {
        return written;
    }
    std::error_code error;
    std::filesystem::rename(pending, data_dir / "life.csv", error);
    if (error) {
        return std::unexpected(std::format("cannot save life.csv: {}", error.message()));
    }
    return {};
}

std::expected<Life, std::string> read_plan(const CsvTable& table) {
    Life life;
    for (const std::vector<std::string>& cells : table.rows) {
        if (const auto added = add_row(life, row_from(cells)); !added) {
            return std::unexpected(added.error());
        }
    }
    return life;
}

}
