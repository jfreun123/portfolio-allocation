/*
 * Plans kept to compare with the one being edited.
 *
 * A saved plan is a copy of life.csv in plans/, named after it, with whatever
 * was ticked. Every plan starts from what is held today, however old it is, so
 * they differ only by what was chosen.
 *
 * use_plan puts a saved plan back. What was there is first saved as
 * replaced_plan, so nothing is lost by trying one.
 *
 * compare_plans gives the plan being edited first, then the saved ones by name.
 * changes are the choices that differ from the plan being edited: decisions on
 * or off, amounts and ages typed in either, and what is ticked. The sizes of
 * things nobody ticked are left out.
 */
#pragma once

#include "app/life/life.hpp"

#include <expected>
#include <filesystem>
#include <string_view>

namespace portfolio::app {

inline constexpr std::string_view replaced_plan = "Before switching";

struct PlanChange {
    std::string decision;
    std::string item;
    std::int64_t now = 0;
    std::int64_t there = 0;
};

struct PlanSummary {
    std::string name;
    Outcome outcome;
    std::optional<int> safe_age;
    std::optional<int> stops;
    std::optional<Money> at_sixty;
    std::optional<Money> spent_after;
    Money at_end;
    Money home_at_end;
    int last_age = 0;
    int ticked = 0;
    std::vector<PlanChange> changes;
    std::string problem;
};

std::expected<std::vector<PlanSummary>, std::string> compare_plans(const std::filesystem::path& data_dir, const Holdings& today,
                                                                   std::optional<int> age_from_birth);
std::expected<void, std::string> save_plan(const std::filesystem::path& data_dir, const std::string& name);
std::expected<void, std::string> use_plan(const std::filesystem::path& data_dir, const std::string& name);
std::expected<void, std::string> delete_plan(const std::filesystem::path& data_dir, const std::string& name);

}
