/*
 * C interface to the portfolio engine, for the Swift app.
 *
 * Every function returns a JSON document in a string the caller must hand
 * back to pf_free. The document always has "ok"; when it is false, "error"
 * says why. Money is integer cents throughout.
 */
#ifndef PORTFOLIO_C_H
#define PORTFOLIO_C_H

#ifdef __cplusplus
extern "C" {
#endif

char* pf_overview(const char* data_dir, const char* date);
char* pf_import(const char* data_dir, const char* export_path);
char* pf_add_explanation(const char* data_dir, const char* date, const char* account, const char* symbol,
                         const char* reason, const char* amount, const char* note);
void pf_free(char* text);

#ifdef __cplusplus
}
#endif

#endif
