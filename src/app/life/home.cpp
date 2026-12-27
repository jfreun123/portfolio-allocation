#include "app/life/home.hpp"

#include "app/life/items.hpp"
#include "app/life/path.hpp"

#include <algorithm>

namespace portfolio::app {

double Mortgage::payment() const {
    const int months = mortgage_years * 12;
    return monthly_rate == 0.0 ? borrowed / months : borrowed * monthly_rate / (1.0 - grown(monthly_rate, -months));
}

double Mortgage::owed(int years) const {
    const int months = std::min(years, mortgage_years) * 12;
    const double growth = grown(monthly_rate, months);
    const double paid = monthly_rate == 0.0 ? payment() * months : payment() * (growth - 1.0) / monthly_rate;
    return std::max(borrowed * growth - paid, 0.0);
}

Home home_after(const Decision& decision, int bought_in, int since, double raise) {
    if (!owns_home(decision)) {
        return {};
    }
    const auto today = static_cast<double>(effect(decision, "asset_price"));
    const double rise = effect(decision, "asset_growth") / whole_percent;
    const double down = std::clamp(effect(decision, "asset_down", 10'000) / whole_percent, 0.0, 1.0);
    const double help = effect(decision, "asset_help") * grown(raise, bought_in);
    const double price = today * grown(rise, bought_in);
    const double due = price * down;
    const double left_of_help = std::max(help - due, 0.0);
    const Mortgage mortgage{.borrowed = std::max(price * (1.0 - down) - left_of_help, 0.0),
                            .monthly_rate = effect(decision, "asset_rate") / (whole_percent * 12.0)};
    return {.worth = today * grown(rise, bought_in + since),
            .owed = mortgage.owed(since),
            .repaid = since < mortgage_years ? mortgage.payment() * 12.0 : 0.0,
            .upfront = std::max(due - help, 0.0)};
}

}
