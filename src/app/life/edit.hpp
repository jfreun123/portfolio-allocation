/*
 * Changes to the plan in life.csv, one row at a time.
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
 */
#pragma once

#include <expected>
#include <filesystem>
#include <string>

namespace portfolio::app {

std::expected<void, std::string> set_life(const std::filesystem::path& data_dir, const std::string& kind,
                                          const std::string& name, const std::string& item, const std::string& value);
std::expected<void, std::string> add_decision(const std::filesystem::path& data_dir, const std::string& template_name,
                                              const std::string& name);
std::expected<void, std::string> rename_decision(const std::filesystem::path& data_dir, const std::string& from,
                                                 const std::string& to);
std::expected<void, std::string> delete_decision(const std::filesystem::path& data_dir, const std::string& name);

}
