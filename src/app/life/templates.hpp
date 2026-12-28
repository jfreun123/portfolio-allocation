/*
 * The kinds of decision that can be added, with the words that explain each and
 * the changes it starts with. An empty value is worked out in defaults.hpp, and
 * one that starts with + is added to what is spent already.
 *
 * is_at_least_now keeps a cost from going below what it was. Kinds that are no
 * longer offered stay here for the plans that use them.
 */
#pragma once

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace portfolio::app {

namespace kinds {

inline constexpr std::string_view change_jobs = "Change jobs";
inline constexpr std::string_view teacher = "Become a teacher";
inline constexpr std::string_view retire = "Retire / FI";
inline constexpr std::string_view marry = "Get married";
inline constexpr std::string_view have_kids = "Have kids";
inline constexpr std::string_view social_security = "Social Security";

}

struct Template {
    std::string_view name;
    std::string_view about;
    std::vector<std::pair<std::string_view, std::string_view>> effects;
    bool is_at_least_now = false;
    bool is_offered = true;

    std::string_view value(std::string_view item) const;
};

const std::vector<Template>& templates();
const Template* find_template(std::string_view name);
bool is_job_kind(std::string_view kind);
std::vector<std::string> decision_templates();

}
