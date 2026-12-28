#include "app/verify.hpp"

#include "core/csv.hpp"
#include "core/lists.hpp"
#include "core/money.hpp"
#include "import/parse_export.hpp"
#include "oop/import.hpp"
#include "oop/loader.hpp"

#include <cstdint>
#include <format>
#include <memory>

namespace portfolio::app {

namespace {

constexpr int loose_price_percent = 2;
constexpr std::int64_t loose_cash_cents = 100;

void compare_account(Verification& result, const broker::Account& source, const oop::Account& account,
                     const std::vector<oop::SecurityInfo>& securities) {
    const std::string& name = account.name();
    const bool same_day = result.snapshot_date == result.file_date;
    std::vector<std::string> seen;
    for (const broker::Position& position : source.positions) {
        const std::string reported = position.is_cash ? "CASH" : position.symbol;
        const oop::SecurityInfo* security = oop::find_security(securities, reported);
        const std::string symbol = security != nullptr ? security->symbol : reported;
        seen.push_back(symbol);
        ++result.positions_checked;

        const oop::Holding* holding = account.find(symbol);
        if (holding == nullptr) {
            if (position.market_value != Money{}) {
                result.mismatches.push_back(Mismatch{name, symbol, "position is not in the snapshot", "missing",
                                                     format_money(position.market_value)});
            }
            continue;
        }
        if (position.shares) {
            if (!holding->shares() || *holding->shares() != *position.shares) {
                result.mismatches.push_back(
                    Mismatch{name, symbol, "share count differs",
                             holding->shares() ? format_quantity(*holding->shares()) : "none",
                             format_quantity(*position.shares)});
            }
        }
        if (same_day && position.price && holding->price() && position.price->ten_thousandths > 0) {
            const std::int64_t file_price = position.price->ten_thousandths;
            const std::int64_t gap = magnitude(holding->price()->ten_thousandths - file_price);
            if (gap * 100 > file_price * loose_price_percent) {
                result.mismatches.push_back(Mismatch{name, symbol,
                                                     std::format("price differs by more than {}%",
                                                                 loose_price_percent),
                                                     format_price(*holding->price()),
                                                     format_price(*position.price)});
            }
        }
        if (same_day && !position.shares &&
            magnitude((holding->value() - position.market_value).cents) > loose_cash_cents) {
            result.mismatches.push_back(Mismatch{name, symbol, "value differs", format_money(holding->value()),
                                                 format_money(position.market_value)});
        }
    }
    for (const std::unique_ptr<oop::Holding>& holding : account.holdings()) {
        bool found = false;
        for (const std::string& symbol : seen) {
            found = found || symbol == holding->symbol();
        }
        if (!found && holding->value() != Money{}) {
            result.mismatches.push_back(Mismatch{name, holding->symbol(), "position is not in the file",
                                                 format_money(holding->value()), "missing"});
        }
    }
}

}

std::expected<Verification, std::string> verify_against(const std::filesystem::path& data_dir,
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
    if (dates->empty()) {
        return std::unexpected("there is no snapshot to check against");
    }
    Date snapshot_date = dates->front();
    for (Date candidate : *dates) {
        if (candidate <= exported->as_of) {
            snapshot_date = candidate;
        }
    }
    const auto portfolio = oop::read_snapshot(data_dir, *scheme, snapshot_date);
    if (!portfolio) {
        return std::unexpected(portfolio.error());
    }
    const auto accounts = read_csv(data_dir / "accounts.csv");
    if (!accounts) {
        return std::unexpected(accounts.error());
    }
    const auto securities = oop::read_securities(data_dir);
    if (!securities) {
        return std::unexpected(securities.error());
    }

    Verification result;
    result.source = exported->source;
    result.file_date = exported->as_of;
    result.snapshot_date = snapshot_date;

    for (const broker::Account& source : exported->accounts) {
        const std::string name = oop::resolve_account(*accounts, source.name);
        const oop::Account* account = portfolio->find_account(name);
        if (account == nullptr) {
            result.mismatches.push_back(Mismatch{name, "", "account is not in the snapshot", "missing", "present"});
            continue;
        }
        compare_account(result, source, *account, *securities);
    }
    return result;
}

}
