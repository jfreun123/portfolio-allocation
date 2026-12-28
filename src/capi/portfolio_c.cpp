#include "portfolio_c.h"

#include "app/backup.hpp"
#include "app/contributions.hpp"
#include "app/estimate.hpp"
#include "app/gains.hpp"
#include "app/history.hpp"
#include "app/import_file.hpp"
#include "app/labels.hpp"
#include "app/life/edit.hpp"
#include "app/life/life.hpp"
#include "app/life/plans.hpp"
#include "app/life/replay.hpp"
#include "app/life/today.hpp"
#include "app/life/track.hpp"
#include "app/life/work_out.hpp"
#include "app/performance.hpp"
#include "app/profile.hpp"
#include "app/reviews.hpp"
#include "app/swings.hpp"
#include "app/transactions.hpp"
#include "app/verify.hpp"
#include "app/years.hpp"
#include "capi/history_json.hpp"
#include "capi/json.hpp"
#include "capi/life_json.hpp"
#include "capi/portfolio_json.hpp"
#include "core/csv.hpp"
#include "core/date.hpp"
#include "core/log.hpp"
#include "oop/import.hpp"
#include "oop/reconcile.hpp"

#include <cstdlib>
#include <cstring>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace portfolio;
using capi::Json;

char* duplicate(const std::string& text) {
    void* memory = std::malloc(text.size() + 1);
    if (memory == nullptr) {
        return nullptr;
    }
    std::memcpy(memory, text.c_str(), text.size() + 1);
    return static_cast<char*>(memory);
}

char* failure(std::string_view message) {
    log(LogLevel::Warning, "answered with an error: {}", message);
    Json json;
    json.begin_object();
    json.member_boolean("ok", false);
    json.member("error", message);
    json.end_object();
    return duplicate(json.text());
}

std::string_view or_empty(const char* text) {
    return text != nullptr ? std::string_view{text} : std::string_view{};
}

std::filesystem::path path_of(const char* text) {
    return std::filesystem::path{or_empty(text)};
}

std::expected<std::optional<Date>, std::string> parse_optional_date(const char* text) {
    if (or_empty(text).empty()) {
        return std::nullopt;
    }
    return parse_date(or_empty(text));
}

char* succeeded() {
    Json json;
    json.begin_object();
    json.member_boolean("ok", true);
    json.end_object();
    return duplicate(json.text());
}

char* outcome(const std::expected<void, std::string>& done) {
    return done ? succeeded() : failure(done.error());
}

template <typename Found, typename ToJson>
char* answer(const std::expected<Found, std::string>& found, const ToJson& to_json) {
    return found ? duplicate(to_json(*found)) : failure(found.error());
}

}

char* pf_overview(const char* data_dir, const char* date_text, const char* from_text) {
    const auto date = parse_optional_date(date_text);
    const auto from = parse_optional_date(from_text);
    if (!date || !from) {
        return failure(date ? from.error() : date.error());
    }
    return answer(capi::read_overview(path_of(data_dir), *date, *from), capi::overview_json);
}

char* pf_history(const char* data_dir, int include_estimates, const char* from_text) {
    const auto from = parse_optional_date(from_text);
    return from ? answer(app::performance(path_of(data_dir), include_estimates != 0, *from), capi::performance_json) : failure(from.error());
}

char* pf_contributions(const char* data_dir) {
    return answer(app::contributions(path_of(data_dir)), capi::contributions_json);
}

char* pf_gains(const char* data_dir_text) {
    const std::filesystem::path data_dir = path_of(data_dir_text);
    return app::has_history(data_dir) ? answer(app::gains(data_dir), capi::gains_json) : duplicate(capi::gains_json({}));
}

char* pf_swings(const char* data_dir_text, const char* from_text) {
    const std::filesystem::path data_dir = path_of(data_dir_text);
    const auto from = parse_date(or_empty(from_text));
    if (!from) {
        return failure(from.error());
    }
    return app::has_history(data_dir) ? answer(app::swings(data_dir, *from), capi::swings_json) : duplicate(capi::swings_json({}));
}

char* pf_years(const char* data_dir, const char* account) {
    return answer(app::years(path_of(data_dir), std::string{or_empty(account)}), capi::years_json);
}

char* pf_merge_transactions(const char* data_dir, const char* fetched_path) {
    return answer(app::merge_transactions(path_of(data_dir), path_of(fetched_path)), capi::merged_json);
}

char* pf_build_estimates(const char* data_dir, const char* start_text) {
    const auto start = parse_date(or_empty(start_text));
    return start ? answer(app::build_estimates(path_of(data_dir), *start), capi::estimates_json) : failure(start.error());
}

char* pf_verify(const char* data_dir, const char* export_path) {
    return answer(app::verify_against(path_of(data_dir), path_of(export_path)), capi::verification_json);
}

char* pf_import(const char* data_dir, const char* export_path) {
    return answer(app::import_file(path_of(data_dir), path_of(export_path)), capi::import_json);
}

char* pf_review(const char* data_dir_text, const char* date_text, const char* account, const char* symbol,
                const char* event_text, const char* note) {
    const auto date = parse_date(or_empty(date_text));
    if (!date) {
        return failure(date.error());
    }
    const auto event = oop::parse_event(or_empty(event_text));
    if (!event) {
        return failure(event.error());
    }
    const oop::Review review{std::string{or_empty(account)}, std::string{or_empty(symbol)}, *event,
                             std::string{or_empty(note)}};
    const auto added = app::add_review(path_of(data_dir_text), *date, review);
    return outcome(added);
}

char* pf_resolve_account(const char* data_dir_text, const char* label_text) {
    const auto accounts = read_csv(path_of(data_dir_text) / "accounts.csv");
    if (!accounts) {
        return failure(accounts.error());
    }
    const auto name_column = accounts->column("account");
    if (!name_column) {
        return failure("accounts: " + name_column.error());
    }
    const std::string resolved = oop::resolve_account(*accounts, std::string{or_empty(label_text)});
    bool is_known = false;
    for (const std::vector<std::string>& cells : accounts->rows) {
        if (cells[*name_column] == resolved) {
            is_known = true;
        }
    }
    Json json;
    json.begin_object();
    json.member_boolean("ok", true);
    json.member("account", is_known ? resolved : "");
    json.end_object();
    return duplicate(json.text());
}

char* pf_set_category(const char* data_dir, const char* symbol, const char* category) {
    const auto changed = app::set_category(path_of(data_dir), std::string{or_empty(symbol)},
                                           std::string{or_empty(category)});
    return outcome(changed);
}

char* pf_set_tax_type(const char* data_dir, const char* account, const char* tax_type_text) {
    const auto tax_type = parse_tax_type(or_empty(tax_type_text));
    if (!tax_type) {
        return failure(tax_type.error());
    }
    const auto changed =
        app::set_tax_type(path_of(data_dir), std::string{or_empty(account)}, *tax_type);
    return outcome(changed);
}

char* pf_set_year(const char* data_dir, const char* year_text, const char* field, const char* value) {
    const auto day = parse_date(std::string{or_empty(year_text)} + "-01-01");
    if (!day) {
        return failure("That is not a year.");
    }
    const auto saved = app::set_year(path_of(data_dir), static_cast<int>(day->year()),
                                     std::string{or_empty(field)}, std::string{or_empty(value)});
    return outcome(saved);
}

char* pf_life(const char* data_dir_text) {
    const std::filesystem::path data_dir = path_of(data_dir_text);
    const auto today = app::read_today(data_dir);
    if (!today) {
        return failure(today.error());
    }
    const auto life = app::life(data_dir, today->holdings, today->age);
    if (!life) {
        return failure(life.error());
    }
    return duplicate(capi::life_json(*life, *today));
}

char* pf_plans(const char* data_dir_text) {
    const std::filesystem::path data_dir = path_of(data_dir_text);
    const auto today = app::read_today(data_dir);
    if (!today) {
        return failure(today.error());
    }
    const auto plans = app::compare_plans(data_dir, today->holdings, today->age);
    return plans ? duplicate(capi::plans_json(*plans)) : failure(plans.error());
}

char* pf_track(const char* data_dir_text) {
    const std::filesystem::path data_dir = path_of(data_dir_text);
    const auto today = app::read_today(data_dir);
    if (!today) {
        return failure(today.error());
    }
    const auto tracks = app::track(data_dir, today->holdings, today->age);
    return tracks ? duplicate(capi::track_json(*tracks)) : failure(tracks.error());
}

char* pf_replay(const char* data_dir_text, int first_year) {
    const std::filesystem::path data_dir = path_of(data_dir_text);
    const auto today = app::read_today(data_dir);
    if (!today) {
        return failure(today.error());
    }
    const auto life = app::life(data_dir, today->holdings, today->age);
    return life ? duplicate(capi::replay_json(app::replay_years(*life, today->holdings, first_year))) : failure(life.error());
}

char* pf_save_plan(const char* data_dir, const char* name) {
    const auto saved = app::save_plan(path_of(data_dir), std::string{or_empty(name)});
    return outcome(saved);
}

char* pf_use_plan(const char* data_dir, const char* name) {
    const auto used = app::use_plan(path_of(data_dir), std::string{or_empty(name)});
    return outcome(used);
}

char* pf_delete_plan(const char* data_dir, const char* name) {
    const auto deleted = app::delete_plan(path_of(data_dir), std::string{or_empty(name)});
    return outcome(deleted);
}

char* pf_set_life(const char* data_dir, const char* kind, const char* name, const char* item, const char* value) {
    const auto saved =
        app::set_life(path_of(data_dir), std::string{or_empty(kind)}, std::string{or_empty(name)},
                      std::string{or_empty(item)}, std::string{or_empty(value)});
    return outcome(saved);
}

char* pf_add_decision(const char* data_dir, const char* template_name, const char* name) {
    const auto saved = app::add_decision(path_of(data_dir),
                                         std::string{or_empty(template_name)}, std::string{or_empty(name)});
    return outcome(saved);
}

char* pf_rename_decision(const char* data_dir, const char* from, const char* to) {
    const auto saved = app::rename_decision(path_of(data_dir), std::string{or_empty(from)},
                                            std::string{or_empty(to)});
    return outcome(saved);
}

char* pf_delete_decision(const char* data_dir, const char* name) {
    const auto saved = app::delete_decision(path_of(data_dir), std::string{or_empty(name)});
    return outcome(saved);
}

char* pf_set_birth_date(const char* data_dir_text, const char* date_text) {
    const std::filesystem::path data_dir = path_of(data_dir_text);
    std::optional<Date> birth;
    if (!or_empty(date_text).empty()) {
        const auto parsed = parse_date(or_empty(date_text));
        if (!parsed) {
            return failure(parsed.error());
        }
        birth = *parsed;
    }
    const auto saved = app::set_birth_date(data_dir, birth);
    return outcome(saved);
}

char* pf_backup(const char* data_dir_text, const char* destination_text) {
    const std::filesystem::path data_dir = path_of(data_dir_text);
    const std::filesystem::path destination =
        or_empty(destination_text).empty() ? data_dir / "backups" : path_of(destination_text);
    const auto saved = app::backup(data_dir, destination, "manual");
    if (!saved) {
        return failure(saved.error());
    }
    Json json;
    json.begin_object();
    json.member_boolean("ok", true);
    json.member("path", saved->string());
    json.end_object();
    return duplicate(json.text());
}

char* pf_log_to(const char* path) {
    const auto opened = log_to_file(path_of(path));
    return outcome(opened);
}

void pf_log(const char* text) {
    log(LogLevel::Info, "{}", or_empty(text));
}

void pf_free(char* text) {
    std::free(text);
}
