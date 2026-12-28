#include "core/csv.hpp"

#include <format>
#include <fstream>
#include <sstream>

namespace portfolio {

namespace {

std::string trimmed(const std::string& text) {
    const std::string_view spaces = " \t";
    const std::size_t first = text.find_first_not_of(spaces);
    if (first == std::string::npos) {
        return "";
    }
    const std::size_t last = text.find_last_not_of(spaces);
    return text.substr(first, last - first + 1);
}

}

std::expected<std::size_t, std::string> CsvTable::column(std::string_view name) const {
    for (std::size_t i = 0; i < header.size(); ++i) {
        if (header[i] == name) {
            return i;
        }
    }
    return std::unexpected(std::format("missing column '{}'", name));
}

std::expected<std::vector<std::size_t>, std::string> CsvTable::columns(
    std::initializer_list<std::string_view> names) const {
    std::vector<std::size_t> indices;
    for (std::string_view name : names) {
        const auto index = column(name);
        if (!index) {
            return std::unexpected(index.error());
        }
        indices.push_back(*index);
    }
    return indices;
}

std::string csv_field(std::string_view text) {
    if (text.find_first_of(",\"\n\r") == std::string_view::npos) {
        return std::string{text};
    }
    std::string quoted = "\"";
    for (char c : text) {
        if (c == '"') {
            quoted += '"';
        }
        quoted += c;
    }
    quoted += '"';
    return quoted;
}

std::expected<std::vector<std::vector<std::string>>, std::string> parse_csv_records(std::string_view text) {
    std::vector<std::vector<std::string>> records;
    std::vector<std::string> record;
    std::string field;
    bool in_quotes = false;
    bool record_has_content = false;

    const auto end_record = [&] {
        if (record_has_content) {
            record.push_back(trimmed(field));
            records.push_back(record);
        }
        record.clear();
        field.clear();
        record_has_content = false;
    };

    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (in_quotes) {
            if (c != '"') {
                field += c;
            } else if (i + 1 < text.size() && text[i + 1] == '"') {
                field += '"';
                ++i;
            } else {
                in_quotes = false;
            }
            continue;
        }
        if (c == '"') {
            in_quotes = true;
            record_has_content = true;
        } else if (c == ',') {
            record.push_back(trimmed(field));
            field.clear();
            record_has_content = true;
        } else if (c == '\n') {
            end_record();
        } else if (c != '\r') {
            field += c;
            record_has_content = true;
        }
    }
    if (in_quotes) {
        return std::unexpected("unterminated quoted field");
    }
    end_record();
    return records;
}

std::expected<CsvTable, std::string> parse_csv(std::string_view text) {
    const auto parsed = parse_csv_records(text);
    if (!parsed) {
        return std::unexpected(parsed.error());
    }
    const std::vector<std::vector<std::string>>& records = *parsed;
    if (records.empty()) {
        return std::unexpected("no header row");
    }

    CsvTable table;
    table.header = records[0];
    for (std::size_t i = 1; i < records.size(); ++i) {
        if (records[i].size() != table.header.size()) {
            return std::unexpected(std::format("row {} has {} fields, expected {}", i, records[i].size(),
                                               table.header.size()));
        }
        table.rows.push_back(records[i]);
    }
    return table;
}

std::expected<std::string, std::string> read_text(const std::filesystem::path& path) {
    std::ifstream file{path};
    if (!file) {
        return std::unexpected(std::format("cannot open {}", path.string()));
    }
    std::ostringstream contents;
    contents << file.rdbuf();
    std::string text = contents.str();
    const std::string_view byte_order_mark = "\xEF\xBB\xBF";
    if (text.starts_with(byte_order_mark)) {
        text.erase(0, byte_order_mark.size());
    }
    return text;
}

std::expected<CsvTable, std::string> read_csv(const std::filesystem::path& path) {
    const auto text = read_text(path);
    if (!text) {
        return std::unexpected(text.error());
    }
    auto table = parse_csv(*text);
    if (!table) {
        return std::unexpected(std::format("{}: {}", path.string(), table.error()));
    }
    return table;
}

std::expected<void, std::string> write_csv(const std::filesystem::path& path, const CsvTable& table) {
    std::string text;
    for (std::size_t i = 0; i < table.header.size(); ++i) {
        text += (i > 0 ? "," : "") + csv_field(table.header[i]);
    }
    text += '\n';
    for (const std::vector<std::string>& cells : table.rows) {
        for (std::size_t i = 0; i < cells.size(); ++i) {
            text += (i > 0 ? "," : "") + csv_field(cells[i]);
        }
        text += '\n';
    }
    std::ofstream file{path};
    file << text;
    file.close();
    if (!file) {
        return std::unexpected(std::format("cannot write {}", path.string()));
    }
    return {};
}

bool has_value(const CsvTable& table, std::size_t column, std::string_view value) {
    for (const std::vector<std::string>& cells : table.rows) {
        if (cells[column] == value) {
            return true;
        }
    }
    return false;
}

std::expected<void, std::string> append_row(const std::filesystem::path& path, const CsvTable& table,
                                            const CsvFields& fields) {
    std::string line;
    for (std::size_t i = 0; i < table.header.size(); ++i) {
        if (i > 0) {
            line += ',';
        }
        for (const auto& [name, value] : fields) {
            if (name == table.header[i]) {
                line += csv_field(value);
            }
        }
    }
    const auto existing = read_text(path);
    if (!existing) {
        return std::unexpected(existing.error());
    }
    std::ofstream file{path, std::ios::app};
    if (!existing->empty() && existing->back() != '\n') {
        file << '\n';
    }
    file << line << '\n';
    file.close();
    if (!file) {
        return std::unexpected(std::format("cannot write {}", path.string()));
    }
    return {};
}

}
