#include "oop/import.hpp"

#include "oop/loader.hpp"

#include <cstdint>
#include <format>
#include <memory>
#include <utility>

namespace portfolio::oop {

namespace {

bool contains(const std::vector<std::string>& values, std::string_view value) {
    for (const std::string& candidate : values) {
        if (candidate == value) {
            return true;
        }
    }
    return false;
}

bool differs_by_more_than(Money a, Money b, std::int64_t cents) {
    const Money gap = a < b ? b - a : a - b;
    return gap.cents > cents;
}


}

std::expected<std::vector<SecurityInfo>, std::string> load_securities(const CsvTable& table) {
    const auto columns = table.columns({"symbol", "category", "note"});
    if (!columns) {
        return std::unexpected("securities: " + columns.error());
    }
    const std::vector<std::size_t>& c = *columns;
    const auto formerly_column = table.column("formerly");
    const auto import_column = table.column("import_symbol");

    std::vector<SecurityInfo> securities;
    for (std::size_t row = 0; row < table.rows.size(); ++row) {
        const std::vector<std::string>& cells = table.rows[row];
        if (find_security(securities, cells[c[0]]) != nullptr) {
            return std::unexpected(std::format("securities line {}: duplicate symbol '{}'", row + 2, cells[c[0]]));
        }
        const std::string formerly = formerly_column ? cells[*formerly_column] : "";
        const std::string import_symbol = import_column ? cells[*import_column] : "";
        securities.push_back(SecurityInfo{cells[c[0]], cells[c[1]], cells[c[2]], formerly, import_symbol});
    }
    return securities;
}

std::expected<std::vector<SecurityInfo>, std::string> read_securities(const std::filesystem::path& data_dir) {
    const std::filesystem::path path = data_dir / "securities.csv";
    if (!std::filesystem::exists(path)) {
        return std::vector<SecurityInfo>{};
    }
    const auto table = read_csv(path);
    if (!table) {
        return std::unexpected(table.error());
    }
    return load_securities(*table);
}

std::expected<ImportOutcome, std::string> import_positions(const broker::Export& exported, const CsvTable& accounts,
                                                           const std::vector<SecurityInfo>& securities,
                                                           const CategoryScheme& scheme, const Portfolio* base) {
    CsvTable no_holdings;
    no_holdings.header = {"account", "symbol", "name", "category", "shares", "price", "value", "note"};
    auto skeleton = load_portfolio(accounts, no_holdings, scheme, exported.as_of);
    if (!skeleton) {
        return std::unexpected(skeleton.error());
    }
    ImportOutcome outcome{std::move(*skeleton), {}, {}};
    std::vector<std::string> missing;
    std::vector<std::string> imported_accounts;

    for (const broker::Account& source : exported.accounts) {
        const std::string account_name = resolve_account(accounts, source.name);
        Account* account = outcome.portfolio.find_account(account_name);
        if (account == nullptr) {
            return std::unexpected(std::format(
                "{} account '{}' is not in accounts.csv, as an account or an import_name", exported.source,
                source.name));
        }
        imported_accounts.push_back(account_name);
        for (const broker::Position& position : source.positions) {
            const std::string reported = position.is_cash ? "CASH" : position.symbol;
            const SecurityInfo* security = find_security(securities, reported);
            if (security == nullptr) {
                if (!contains(missing, reported)) {
                    missing.push_back(reported);
                }
                continue;
            }
            const std::string& symbol = security->symbol;
            if (scheme.find(security->category) == nullptr) {
                return std::unexpected(
                    std::format("securities.csv gives {} the unknown category '{}'", symbol, security->category));
            }
            if (account->find(symbol) != nullptr) {
                return std::unexpected(std::format("'{}' appears twice in '{}'", symbol, account_name));
            }

            std::unique_ptr<Holding> holding;
            if (position.shares && position.price) {
                holding = std::make_unique<SharePosition>(symbol, position.description, security->category,
                                                          security->note, *position.shares, *position.price);
                if (differs_by_more_than(holding->value(), position.market_value, 1)) {
                    outcome.warnings.push_back(
                        std::format("{} / {}: shares times price is {}, {} reports {}", account_name, symbol,
                                    format_money(holding->value()), exported.source,
                                    format_money(position.market_value)));
                }
            } else {
                const std::string name = position.is_cash ? "Cash" : position.description;
                holding = std::make_unique<ValueHolding>(symbol, name, security->category, security->note,
                                                         position.market_value);
            }
            holding->set_cost_basis(position.cost_basis);
            account->add(std::move(holding));
        }

        if (missing.empty() && source.reported_total) {
            const Money value = account->value();
            const Money gap = value < *source.reported_total ? *source.reported_total - value
                                                             : value - *source.reported_total;
            auto allowed = static_cast<std::int64_t>(source.positions.size());
            if (value.cents / 20'000 > allowed) {
                allowed = value.cents / 20'000;
            }
            if (gap.cents > allowed) {
                outcome.warnings.push_back(std::format("{}: positions add up to {}, {} reports {}", account_name,
                                                       format_money(value), exported.source,
                                                       format_money(*source.reported_total)));
            }
        }
    }

    if (!missing.empty()) {
        std::string list;
        for (const std::string& symbol : missing) {
            list += list.empty() ? symbol : ", " + symbol;
        }
        return std::unexpected(std::format("give these symbols a category in securities.csv first: {}", list));
    }

    if (base != nullptr) {
        for (const Account& old_account : base->accounts()) {
            Account* account = outcome.portfolio.find_account(old_account.name());
            if (account == nullptr || old_account.holdings().empty() ||
                contains(imported_accounts, old_account.name())) {
                continue;
            }
            for (const std::unique_ptr<Holding>& holding : old_account.holdings()) {
                account->add(holding->clone());
            }
            outcome.carried_forward.push_back(old_account.name());
        }
    }
    return outcome;
}

std::vector<Rename> renames_from(const std::vector<SecurityInfo>& securities) {
    std::vector<Rename> renames;
    for (const SecurityInfo& security : securities) {
        if (!security.formerly.empty()) {
            renames.push_back(Rename{security.formerly, security.symbol});
        }
    }
    return renames;
}

bool lists(const std::string& separated, std::string_view wanted) {
    std::size_t start = 0;
    while (start <= separated.size()) {
        std::size_t end = separated.find('|', start);
        if (end == std::string::npos) {
            end = separated.size();
        }
        if (end > start && separated.compare(start, end - start, wanted) == 0) {
            return true;
        }
        start = end + 1;
    }
    return false;
}

const SecurityInfo* find_security(const std::vector<SecurityInfo>& securities, std::string_view symbol) {
    for (const SecurityInfo& security : securities) {
        if (security.symbol == symbol) {
            return &security;
        }
    }
    for (const SecurityInfo& security : securities) {
        if (lists(security.import_symbol, symbol)) {
            return &security;
        }
    }
    return nullptr;
}

std::string resolve_account(const CsvTable& accounts, const std::string& label) {
    const auto name_column = accounts.column("account");
    const auto alias_column = accounts.column("import_name");
    if (!name_column || !alias_column) {
        return label;
    }
    for (const std::vector<std::string>& cells : accounts.rows) {
        if (lists(cells[*alias_column], label)) {
            return cells[*name_column];
        }
    }
    return label;
}

std::string to_holdings_csv(const Portfolio& portfolio) {
    std::string csv = "account,symbol,name,category,shares,price,value,cost_basis,note\n";
    for (const Account& account : portfolio.accounts()) {
        for (const std::unique_ptr<Holding>& holding : account.holdings()) {
            const bool by_shares = holding->shares() && holding->price();
            const std::string shares = by_shares ? plain_quantity(*holding->shares()) : "";
            const std::string price = by_shares ? plain_price(*holding->price()) : "";
            const std::string value = by_shares ? "" : plain_money(holding->value());
            const std::string cost_basis = holding->cost_basis() ? plain_money(*holding->cost_basis()) : "";
            csv += std::format("{},{},{},{},{},{},{},{},{}\n", csv_field(account.name()),
                               csv_field(holding->symbol()), csv_field(holding->name()),
                               csv_field(holding->category()), shares, price, value, cost_basis,
                               csv_field(holding->note()));
        }
    }
    return csv;
}

}
