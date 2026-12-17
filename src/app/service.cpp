#include "app/service.hpp"

#include "core/csv.hpp"
#include "import/positions.hpp"
#include "oop/import.hpp"
#include "oop/loader.hpp"

#include <format>
#include <fstream>
#include <system_error>
#include <utility>

namespace portfolio::app {

namespace {

std::string describe_numbers(const oop::Change& change) {
    if (change.kind == oop::ChangeKind::SharesChanged) {
        return std::format("{} -> {} shares", format_quantity(*change.old_shares),
                           format_quantity(*change.new_shares));
    }
    if (change.kind == oop::ChangeKind::PriceChanged) {
        return std::format("{} -> {}", format_price(*change.old_price), format_price(*change.new_price));
    }
    if (change.kind == oop::ChangeKind::Added && change.new_shares) {
        return std::format("{} shares", format_quantity(*change.new_shares));
    }
    if (change.kind == oop::ChangeKind::Removed && change.old_shares) {
        return std::format("{} shares", format_quantity(*change.old_shares));
    }
    return std::format("{} -> {}", format_money(change.old_value), format_money(change.new_value));
}

}

std::optional<Date> previous_snapshot(const std::vector<Date>& dates, Date date) {
    std::optional<Date> previous;
    for (Date candidate : dates) {
        if (candidate < date) {
            previous = candidate;
        }
    }
    return previous;
}

std::expected<Comparison, std::string> compare(const std::filesystem::path& data_dir,
                                               const oop::CategoryScheme& scheme, Date from, Date to) {
    const auto before = oop::read_snapshot(data_dir, scheme, from);
    if (!before) {
        return std::unexpected(before.error());
    }
    const auto after = oop::read_snapshot(data_dir, scheme, to);
    if (!after) {
        return std::unexpected(after.error());
    }
    const auto explanations = oop::read_explanations(data_dir, to);
    if (!explanations) {
        return std::unexpected(explanations.error());
    }
    std::vector<oop::Rename> renames;
    if (std::filesystem::exists(data_dir / "securities.csv")) {
        const auto securities = oop::read_securities(data_dir);
        if (!securities) {
            return std::unexpected(securities.error());
        }
        renames = oop::renames_from(*securities);
    }
    Comparison comparison;
    comparison.changes = oop::diff(*before, *after, renames);
    comparison.report = oop::reconcile(comparison.changes, *explanations);
    return comparison;
}

std::expected<ImportSummary, std::string> import_file(const std::filesystem::path& data_dir,
                                                      const std::filesystem::path& export_path) {
    const auto text = read_text(export_path);
    if (!text) {
        return std::unexpected(text.error());
    }
    const auto exported = broker::parse_export(*text);
    if (!exported) {
        return std::unexpected(exported.error());
    }
    const auto scheme = oop::read_categories(data_dir);
    if (!scheme) {
        return std::unexpected(scheme.error());
    }
    const auto dates = oop::list_snapshots(data_dir);
    if (!dates) {
        return std::unexpected(dates.error());
    }
    const auto accounts = read_csv(data_dir / "accounts.csv");
    if (!accounts) {
        return std::unexpected(accounts.error());
    }
    const auto securities = oop::read_securities(data_dir);
    if (!securities) {
        return std::unexpected(securities.error());
    }

    ImportSummary summary;
    summary.source = exported->source;
    summary.account_count = exported->accounts.size();
    summary.as_of = exported->as_of;
    summary.written = data_dir / "snapshots" / (format_date(summary.as_of) + ".csv");
    summary.merged = std::filesystem::exists(summary.written);
    summary.base_date = summary.merged ? std::optional<Date>{summary.as_of} : previous_snapshot(*dates, summary.as_of);

    std::optional<oop::Portfolio> base;
    if (summary.base_date) {
        auto loaded = oop::read_snapshot(data_dir, *scheme, *summary.base_date);
        if (!loaded) {
            return std::unexpected(loaded.error());
        }
        base = std::move(*loaded);
    }

    auto outcome = oop::import_positions(*exported, *accounts, *securities, *scheme, base ? &*base : nullptr);
    if (!outcome) {
        return std::unexpected(outcome.error());
    }

    std::ofstream file{summary.written};
    file << oop::to_holdings_csv(outcome->portfolio);
    file.close();
    if (!file) {
        return std::unexpected(std::format("cannot write {}", summary.written.string()));
    }

    summary.total = outcome->portfolio.value();
    summary.carried_forward = std::move(outcome->carried_forward);
    summary.warnings = std::move(outcome->warnings);
    return summary;
}

std::expected<void, std::string> add_explanation(const std::filesystem::path& data_dir, Date snapshot,
                                                 const oop::Explanation& explanation) {
    const std::filesystem::path directory = data_dir / "reconciliations";
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    if (error) {
        return std::unexpected(std::format("cannot create {}: {}", directory.string(), error.message()));
    }
    const std::filesystem::path path = directory / (format_date(snapshot) + ".csv");
    const bool is_new = !std::filesystem::exists(path);

    std::ofstream file{path, std::ios::app};
    if (is_new) {
        file << "account,symbol,reason,amount,note\n";
    }
    file << std::format("{},{},{},{},{}\n", csv_field(explanation.account), csv_field(explanation.symbol),
                        oop::to_string(explanation.reason), plain_money(explanation.amount),
                        csv_field(explanation.note));
    file.close();
    if (!file) {
        return std::unexpected(std::format("cannot write {}", path.string()));
    }
    return {};
}

std::string describe(const oop::Change& change) {
    if (change.old_symbol.empty()) {
        return describe_numbers(change);
    }
    return std::format("was {}; {}", change.old_symbol, describe_numbers(change));
}

}
