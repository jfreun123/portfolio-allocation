#include "synthetic/generate.hpp"

#include <format>
#include <memory>
#include <string>

namespace portfolio::synthetic {

namespace {

std::uint64_t mix(std::uint64_t a, std::uint64_t b, std::uint64_t c) {
    std::uint64_t x = a * 0x9E3779B97F4A7C15ull + b * 0xBF58476D1CE4E5B9ull + c * 0x94D049BB133111EBull;
    x ^= x >> 30;
    x *= 0xBF58476D1CE4E5B9ull;
    x ^= x >> 27;
    x *= 0x94D049BB133111EBull;
    x ^= x >> 31;
    return x;
}

}

oop::CategoryScheme make_scheme(const Spec& spec) {
    oop::CategoryScheme scheme;
    for (std::size_t i = 0; i < spec.categories; ++i) {
        const std::string group = i % 4 == 3 ? "" : std::format("Group {}", i % 3);
        const std::string asset_class = i % 4 == 3 ? "" : "Equities";
        scheme.add(oop::Category{std::format("Category {}", i), group, asset_class});
    }
    return scheme;
}

oop::Portfolio make_portfolio(const Spec& spec, const oop::CategoryScheme& scheme, Date as_of, std::uint64_t step) {
    const TaxType tax_types[] = {TaxType::Taxable, TaxType::Roth, TaxType::Traditional};
    const std::size_t extra = step == 0 ? 0 : spec.holdings_per_account / 100 + 1;

    oop::Portfolio portfolio{as_of};
    for (std::size_t a = 0; a < spec.accounts; ++a) {
        oop::Account account{std::format("Account {}", a), "Synthetic", tax_types[a % 3]};
        for (std::size_t k = 0; k < spec.holdings_per_account + extra; ++k) {
            const std::uint64_t identity = mix(spec.seed, a, k);
            const bool is_new = k >= spec.holdings_per_account;
            if (step > 0 && !is_new && identity % 50 == 7) {
                continue;
            }
            const std::size_t symbol_index = (a * 131 + k) % spec.symbols;
            const std::string symbol = std::format("S{}", symbol_index);
            const std::string& category = scheme.categories()[symbol_index % spec.categories].name;

            if (identity % 20 == 3) {
                const std::uint64_t cents = mix(spec.seed, identity, step) % 5'000'000;
                account.add(std::make_unique<oop::ValueHolding>(symbol, "Value holding", category, "",
                                                                Money{static_cast<std::int64_t>(cents)}));
                continue;
            }
            const std::uint64_t share_step = identity % 10 == 1 ? step : 0;
            const std::uint64_t shares = 10'000 + mix(spec.seed, identity, share_step) % 5'000'000;
            const std::uint64_t price = 10'000 + mix(spec.seed, symbol_index, step + 1'000) % 9'000'000;
            account.add(std::make_unique<oop::SharePosition>(symbol, "Share position", category, "",
                                                             Quantity{static_cast<std::int64_t>(shares)},
                                                             Price{static_cast<std::int64_t>(price)}));
        }
        portfolio.add_account(std::move(account));
    }
    return portfolio;
}

}
