#include "app/estimate.hpp"

#include "app/ledger.hpp"
#include "app/rebuild.hpp"
#include "core/csv.hpp"
#include "oop/import.hpp"
#include "oop/loader.hpp"

#include <algorithm>
#include <chrono>
#include <format>
#include <fstream>
#include <system_error>
#include <utility>

namespace portfolio::app {

namespace {

constexpr std::string_view uncategorized = "Uncategorized";

std::expected<void, std::string> remember_alias(const std::filesystem::path& data_dir, const std::string& symbol,
                                                const std::string& code, const std::string& category) {
    const std::filesystem::path path = data_dir / "securities.csv";
    if (!std::filesystem::exists(path)) {
        std::ofstream file{path};
        file << "symbol,category,note,formerly,import_symbol\n";
    }
    auto table = read_csv(path);
    if (!table) {
        return std::unexpected(table.error());
    }
    if (!table->column("import_symbol")) {
        table->header.push_back("import_symbol");
        for (std::vector<std::string>& cells : table->rows) {
            cells.push_back("");
        }
    }
    const auto columns = table->columns({"symbol", "category", "import_symbol"});
    if (!columns) {
        return std::unexpected("securities: " + columns.error());
    }
    for (std::vector<std::string>& cells : table->rows) {
        if (cells[(*columns)[0]] == symbol) {
            std::string& aliases = cells[(*columns)[2]];
            aliases += aliases.empty() ? code : "|" + code;
            return write_csv(path, *table);
        }
    }
    std::vector<std::string> cells(table->header.size());
    cells[(*columns)[0]] = symbol;
    cells[(*columns)[1]] = category;
    cells[(*columns)[2]] = code;
    table->rows.push_back(cells);
    return write_csv(path, *table);
}

std::expected<void, std::string> remember_codes(const Ledger& ledger) {
    for (const auto& [code, symbol] : ledger.learned_codes) {
        const auto saved = remember_alias(ledger.data_dir, symbol, code, category_of(ledger, symbol));
        if (!saved) {
            return saved;
        }
    }
    return {};
}

std::expected<void, std::string> add_uncategorized(const std::filesystem::path& data_dir) {
    const auto scheme = oop::read_categories(data_dir);
    if (!scheme) {
        return std::unexpected(scheme.error());
    }
    if (scheme->find(uncategorized) != nullptr) {
        return {};
    }
    std::ofstream file{data_dir / "categories.csv", std::ios::app};
    file << uncategorized << ",,\n";
    file.close();
    return file ? std::expected<void, std::string>{} : std::unexpected("cannot write categories.csv");
}

}

std::expected<EstimateResult, std::string> build_estimates(const std::filesystem::path& data_dir, Date start) {
    const auto labelled = add_uncategorized(data_dir);
    if (!labelled) {
        return std::unexpected(labelled.error());
    }
    auto ledger = read_ledger(data_dir);
    if (!ledger) {
        return std::unexpected(ledger.error());
    }

    const auto remembered = remember_codes(*ledger);
    if (!remembered) {
        return std::unexpected(remembered.error());
    }

    EstimateResult result;
    result.transactions = ledger->transactions.size();
    result.notes = ledger->notes;
    Validation validation = validate(*ledger);
    result.mismatches = std::move(validation.mismatches);
    for (const std::string& late : validation.late_postings) {
        result.notes.push_back(late);
    }

    const std::filesystem::path folder = data_dir / "estimates";
    std::error_code error;
    std::filesystem::remove_all(folder, error);
    std::filesystem::create_directories(folder, error);
    if (error) {
        return std::unexpected(std::format("cannot create {}: {}", folder.string(), error.message()));
    }

    std::chrono::sys_days day = std::chrono::sys_days(start);
    while (std::chrono::weekday{day} != std::chrono::Friday) {
        day += std::chrono::days{1};
    }
    const std::chrono::sys_days last_real = std::chrono::sys_days(ledger->real_dates.back());
    for (; day <= last_real; day += std::chrono::days{7}) {
        const Date target{day};
        if (std::find(ledger->real_dates.begin(), ledger->real_dates.end(), target) !=
            ledger->real_dates.end()) {
            continue;
        }
        const auto portfolio = rebuild_on(*ledger, target, result.notes);
        if (!portfolio) {
            return std::unexpected(portfolio.error());
        }
        std::ofstream file{folder / (format_date(target) + ".csv")};
        file << oop::to_holdings_csv(*portfolio);
        file.close();
        if (!file) {
            return std::unexpected(std::format("cannot write the estimate for {}", format_date(target)));
        }
        if (result.weeks == 0) {
            result.first = format_date(target);
        }
        result.last = format_date(target);
        ++result.weeks;
    }
    return result;
}

}
