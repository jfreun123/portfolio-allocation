#include "core/tax_type.hpp"

#include <format>

namespace portfolio {

std::expected<TaxType, std::string> parse_tax_type(std::string_view text) {
    if (text == "taxable") {
        return TaxType::Taxable;
    }
    if (text == "roth") {
        return TaxType::Roth;
    }
    if (text == "traditional") {
        return TaxType::Traditional;
    }
    if (text == "unknown") {
        return TaxType::Unknown;
    }
    return std::unexpected(std::format("'{}' is not a tax type (taxable, roth, traditional, unknown)", text));
}

std::string_view to_string(TaxType tax_type) {
    switch (tax_type) {
    case TaxType::Taxable:
        return "taxable";
    case TaxType::Roth:
        return "roth";
    case TaxType::Traditional:
        return "traditional";
    case TaxType::Unknown:
        return "unknown";
    }
    return "unknown";
}

}
