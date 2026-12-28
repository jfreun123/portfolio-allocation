#include "app/labels.hpp"

#include "core/csv.hpp"

#include <format>
#include <fstream>
#include <vector>

namespace portfolio::app {

std::expected<void, std::string> set_category(const std::filesystem::path& data_dir, const std::string& symbol,
                                              const std::string& category) {
    if (symbol.empty() || category.empty()) {
        return std::unexpected("a symbol and a label are both required");
    }
    const std::filesystem::path categories_path = data_dir / "categories.csv";
    const auto categories = read_csv(categories_path);
    if (!categories) {
        return std::unexpected(categories.error());
    }
    const auto category_column = categories->column("category");
    if (!category_column) {
        return std::unexpected("categories: " + category_column.error());
    }
    if (!has_value(*categories, *category_column, category)) {
        const auto added = append_row(categories_path, *categories, {{"category", category}});
        if (!added) {
            return std::unexpected(added.error());
        }
    }

    const std::filesystem::path securities_path = data_dir / "securities.csv";
    if (!std::filesystem::exists(securities_path)) {
        std::ofstream file{securities_path};
        file << "symbol,category,note,formerly\n";
    }
    auto securities = read_csv(securities_path);
    if (!securities) {
        return std::unexpected(securities.error());
    }
    const auto columns = securities->columns({"symbol", "category"});
    if (!columns) {
        return std::unexpected("securities: " + columns.error());
    }
    for (std::vector<std::string>& cells : securities->rows) {
        if (cells[(*columns)[0]] == symbol) {
            cells[(*columns)[1]] = category;
            return write_csv(securities_path, *securities);
        }
    }
    return append_row(securities_path, *securities, {{"symbol", symbol}, {"category", category}});
}

std::expected<void, std::string> set_tax_type(const std::filesystem::path& data_dir, const std::string& account,
                                              TaxType tax_type) {
    const std::filesystem::path path = data_dir / "accounts.csv";
    auto accounts = read_csv(path);
    if (!accounts) {
        return std::unexpected(accounts.error());
    }
    const auto columns = accounts->columns({"account", "tax_type"});
    if (!columns) {
        return std::unexpected("accounts: " + columns.error());
    }
    for (std::vector<std::string>& cells : accounts->rows) {
        if (cells[(*columns)[0]] == account) {
            cells[(*columns)[1]] = std::string{to_string(tax_type)};
            return write_csv(path, *accounts);
        }
    }
    return std::unexpected(std::format("there is no account named '{}'", account));
}

}
