#include "oop/loader.hpp"

#include <algorithm>
#include <format>
#include <memory>
#include <system_error>

namespace portfolio::oop {

namespace {

std::unexpected<std::string> row_error(std::string_view file, std::size_t row, std::string_view message) {
    return std::unexpected(std::format("{} line {}: {}", file, row + 2, message));
}

std::expected<std::unique_ptr<Holding>, std::string> make_holding(
    const std::string& symbol, const std::string& name, const std::string& category, const std::string& note,
    const std::string& shares_text, const std::string& price_text, const std::string& value_text) {
    const bool has_shares = !shares_text.empty();
    const bool has_price = !price_text.empty();
    const bool has_value = !value_text.empty();

    if (has_shares && has_price && !has_value) {
        const auto shares = parse_quantity(shares_text);
        if (!shares) {
            return std::unexpected(shares.error());
        }
        const auto price = parse_price(price_text);
        if (!price) {
            return std::unexpected(price.error());
        }
        return std::make_unique<SharePosition>(symbol, name, category, note, *shares, *price);
    }
    if (has_value && !has_shares && !has_price) {
        const auto value = parse_money(value_text);
        if (!value) {
            return std::unexpected(value.error());
        }
        return std::make_unique<ValueHolding>(symbol, name, category, note, *value);
    }
    return std::unexpected("give either shares and price, or value alone");
}

}

std::expected<CategoryScheme, std::string> load_categories(const CsvTable& categories) {
    const auto columns = categories.columns({"category", "group", "asset_class"});
    if (!columns) {
        return std::unexpected("categories: " + columns.error());
    }
    const std::vector<std::size_t>& c = *columns;

    CategoryScheme scheme;
    for (std::size_t row = 0; row < categories.rows.size(); ++row) {
        const std::vector<std::string>& cells = categories.rows[row];
        const auto added = scheme.add(Category{cells[c[0]], cells[c[1]], cells[c[2]]});
        if (!added) {
            return row_error("categories", row, added.error());
        }
    }
    return scheme;
}

std::expected<Portfolio, std::string> load_portfolio(const CsvTable& accounts, const CsvTable& holdings,
                                                     const CategoryScheme& scheme, Date as_of) {
    Portfolio portfolio{as_of};

    const auto account_columns = accounts.columns({"account", "broker", "tax_type"});
    if (!account_columns) {
        return std::unexpected("accounts: " + account_columns.error());
    }
    const std::vector<std::size_t>& a = *account_columns;

    for (std::size_t row = 0; row < accounts.rows.size(); ++row) {
        const std::vector<std::string>& cells = accounts.rows[row];
        const std::string& name = cells[a[0]];
        if (name.empty()) {
            return row_error("accounts", row, "account name is empty");
        }
        if (portfolio.find_account(name) != nullptr) {
            return row_error("accounts", row, std::format("duplicate account '{}'", name));
        }
        const auto tax_type = parse_tax_type(cells[a[2]]);
        if (!tax_type) {
            return row_error("accounts", row, tax_type.error());
        }
        portfolio.add_account(Account{name, cells[a[1]], *tax_type});
    }

    const auto holding_columns =
        holdings.columns({"account", "symbol", "name", "category", "shares", "price", "value", "note"});
    if (!holding_columns) {
        return std::unexpected("holdings: " + holding_columns.error());
    }
    const std::vector<std::size_t>& h = *holding_columns;
    const auto cost_column = holdings.column("cost_basis");

    for (std::size_t row = 0; row < holdings.rows.size(); ++row) {
        const std::vector<std::string>& cells = holdings.rows[row];
        const std::string& account_name = cells[h[0]];
        const std::string& symbol = cells[h[1]];
        const std::string& category = cells[h[3]];

        Account* account = portfolio.find_account(account_name);
        if (account == nullptr) {
            return row_error("holdings", row, std::format("unknown account '{}'", account_name));
        }
        if (symbol.empty()) {
            return row_error("holdings", row, "symbol is empty");
        }
        if (scheme.find(category) == nullptr) {
            return row_error("holdings", row, std::format("unknown category '{}'", category));
        }
        if (account->find(symbol) != nullptr) {
            return row_error("holdings", row, std::format("'{}' appears twice in '{}'", symbol, account_name));
        }
        auto holding = make_holding(symbol, cells[h[2]], category, cells[h[7]], cells[h[4]], cells[h[5]], cells[h[6]]);
        if (!holding) {
            return row_error("holdings", row, std::format("{}: {}", symbol, holding.error()));
        }
        if (cost_column && !cells[*cost_column].empty()) {
            const auto cost_basis = parse_money(cells[*cost_column]);
            if (!cost_basis) {
                return row_error("holdings", row, std::format("{}: {}", symbol, cost_basis.error()));
            }
            (*holding)->set_cost_basis(*cost_basis);
        }
        account->add(std::move(*holding));
    }
    return portfolio;
}

std::expected<CategoryScheme, std::string> read_categories(const std::filesystem::path& data_dir) {
    const auto table = read_csv(data_dir / "categories.csv");
    if (!table) {
        return std::unexpected(table.error());
    }
    return load_categories(*table);
}

std::expected<std::vector<Date>, std::string> list_snapshots(const std::filesystem::path& data_dir,
                                                             std::string_view folder) {
    const std::filesystem::path directory = data_dir / folder;
    if (folder != "snapshots" && !std::filesystem::exists(directory)) {
        return std::vector<Date>{};
    }
    std::error_code error;
    std::filesystem::directory_iterator entries{directory, error};
    if (error) {
        return std::unexpected(std::format("cannot read {}: {}", directory.string(), error.message()));
    }

    std::vector<Date> dates;
    for (const std::filesystem::directory_entry& entry : entries) {
        if (entry.path().extension() != ".csv") {
            continue;
        }
        const auto date = parse_date(entry.path().stem().string());
        if (date) {
            dates.push_back(*date);
        }
    }
    std::sort(dates.begin(), dates.end());
    return dates;
}

std::expected<Portfolio, std::string> read_snapshot(const std::filesystem::path& data_dir,
                                                    const CategoryScheme& scheme, Date as_of,
                                                    std::string_view folder) {
    const auto accounts = read_csv(data_dir / "accounts.csv");
    if (!accounts) {
        return std::unexpected(accounts.error());
    }
    auto holdings = read_csv(data_dir / folder / (format_date(as_of) + ".csv"));
    if (!holdings) {
        return std::unexpected(holdings.error());
    }
    const std::filesystem::path securities_path = data_dir / "securities.csv";
    if (std::filesystem::exists(securities_path)) {
        const auto securities = read_csv(securities_path);
        if (!securities) {
            return std::unexpected(securities.error());
        }
        const auto known = securities->columns({"symbol", "category"});
        const auto stored = holdings->columns({"symbol", "category"});
        if (known && stored) {
            for (std::vector<std::string>& cells : holdings->rows) {
                for (const std::vector<std::string>& security : securities->rows) {
                    const std::string& label = security[(*known)[1]];
                    if (security[(*known)[0]] == cells[(*stored)[0]] && scheme.find(label) != nullptr) {
                        cells[(*stored)[1]] = label;
                    }
                }
            }
        }
    }
    return load_portfolio(*accounts, *holdings, scheme, as_of);
}

}
