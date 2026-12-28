#include "import/parse_export.hpp"

#include "import/fidelity.hpp"
#include "import/generic.hpp"
#include "import/schwab.hpp"

namespace portfolio::broker {

std::expected<Export, std::string> parse_export(std::string_view text) {
    if (text.starts_with("\"Positions for") || text.starts_with("Positions for")) {
        return schwab::parse_positions(text);
    }
    if (text.starts_with("Account number,Account name")) {
        return fidelity::parse_positions(text);
    }
    if (text.starts_with(generic::header_prefix)) {
        return generic::parse_positions(text);
    }
    return std::unexpected("this is not a Schwab export, a Fidelity export or a positions file");
}

}
