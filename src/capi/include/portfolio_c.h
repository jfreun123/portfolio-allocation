/*
 * C interface to the portfolio engine, for the Swift app.
 *
 * Every function returns a JSON document in a string the caller must hand
 * back to pf_free. The document always has "ok"; when it is false, "error"
 * says why. Money is integer cents throughout.
 *
 * pf_overview compares the snapshot with the one before it unless
 * compare_from names an earlier date; reviews apply only to the default pair.
 *
 * pf_history covers everything stored when from is empty. Otherwise it
 * starts on that exact date, rebuilding what was held then if there is no
 * snapshot or estimate for it, and every return is measured from there.
 *
 * pf_log_to appends what the engine does to a file from then on, and pf_log
 * adds a line of the app's own. Without it nothing is logged.
 */
#ifndef PORTFOLIO_C_H
#define PORTFOLIO_C_H

#ifdef __cplusplus
extern "C" {
#endif

char* pf_overview(const char* data_dir, const char* date, const char* compare_from);
char* pf_history(const char* data_dir, int include_estimates, const char* from);
char* pf_contributions(const char* data_dir);
char* pf_gains(const char* data_dir);
char* pf_swings(const char* data_dir, const char* from);
char* pf_years(const char* data_dir, const char* contribution_account);
char* pf_life(const char* data_dir);
char* pf_plans(const char* data_dir);
char* pf_track(const char* data_dir);
char* pf_replay(const char* data_dir, int first_year);
char* pf_save_plan(const char* data_dir, const char* name);
char* pf_use_plan(const char* data_dir, const char* name);
char* pf_delete_plan(const char* data_dir, const char* name);
char* pf_set_life(const char* data_dir, const char* kind, const char* name, const char* item, const char* value);
char* pf_add_decision(const char* data_dir, const char* template_name, const char* name);
char* pf_rename_decision(const char* data_dir, const char* from, const char* to);
char* pf_delete_decision(const char* data_dir, const char* name);
char* pf_set_birth_date(const char* data_dir, const char* date);
char* pf_set_year(const char* data_dir, const char* year, const char* field, const char* value);
char* pf_merge_transactions(const char* data_dir, const char* fetched_path);
char* pf_build_estimates(const char* data_dir, const char* start_date);
char* pf_import(const char* data_dir, const char* export_path);
char* pf_review(const char* data_dir, const char* date, const char* account, const char* symbol, const char* event,
                const char* note);
char* pf_verify(const char* data_dir, const char* export_path);
char* pf_resolve_account(const char* data_dir, const char* label);
char* pf_set_category(const char* data_dir, const char* symbol, const char* category);
char* pf_set_tax_type(const char* data_dir, const char* account, const char* tax_type);
char* pf_backup(const char* data_dir, const char* destination);
char* pf_log_to(const char* path);
void pf_log(const char* text);
void pf_free(char* text);

#ifdef __cplusplus
}
#endif

#endif
