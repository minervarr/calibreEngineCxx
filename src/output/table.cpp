#include "table.hpp"

#include <algorithm>
#include <cctype>
#include <limits>

namespace ce {

namespace {

constexpr std::string_view kArrow = "\xE2\x86\x92";
constexpr std::string_view kEnDash = "\xE2\x80\x93";

void trim_view(std::string_view &text) {
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front())) != 0) {
        text.remove_prefix(1);
    }
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back())) != 0) {
        text.remove_suffix(1);
    }
}

bool parse_number(std::string_view text, int &number, bool &arrow) {
    trim_view(text);
    arrow = false;
    if (text.rfind(kArrow, 0) == 0) {
        arrow = true;
        text.remove_prefix(kArrow.size());
        trim_view(text);
    }
    if (text.empty()) {
        return false;
    }
    long long value = 0;
    std::size_t digits = 0;
    for (const char c : text) {
        if (std::isdigit(static_cast<unsigned char>(c)) == 0) {
            break;
        }
        if (value <= std::numeric_limits<int>::max() / 10) {
            value = value * 10 + (c - '0');
        }
        ++digits;
    }
    if (digits == 0) {
        return false;
    }
    number = static_cast<int>(std::min<long long>(value, std::numeric_limits<int>::max()));
    return true;
}

bool ends_with(std::string_view text, char c) {
    return !text.empty() && text.back() == c;
}

bool caption_is_excerpt(std::string_view caption) {
    constexpr std::string_view needle = "excerpt";
    if (caption.size() < needle.size()) {
        return false;
    }
    for (std::size_t start = 0; start + needle.size() <= caption.size(); ++start) {
        bool match = true;
        for (std::size_t i = 0; i < needle.size(); ++i) {
            if (std::tolower(static_cast<unsigned char>(caption[start + i])) != needle[i]) {
                match = false;
                break;
            }
        }
        if (match) {
            return true;
        }
    }
    return false;
}

std::string_view cell_text(const TableShape &table, const TableCellRef &ref) {
    if (!ref.valid || ref.row >= table.rows.size() || ref.cell >= table.rows[ref.row].cells.size()) {
        return {};
    }
    return table.rows[ref.row].cells[ref.cell].text;
}

bool has_any_colspan(const TableShape &table) {
    for (const auto &row : table.rows) {
        for (const auto &cell : row.cells) {
            if (cell.colspan > 1) {
                return true;
            }
        }
    }
    return false;
}

bool has_any_rowspan(const TableShape &table) {
    for (const auto &row : table.rows) {
        for (const auto &cell : row.cells) {
            if (cell.rowspan > 1) {
                return true;
            }
        }
    }
    return false;
}

bool has_interior_rowspan(const TableShape &table, const TableGrid &grid) {
    for (std::size_t r = 0; r < table.rows.size(); ++r) {
        for (std::size_t c = 0; c < table.rows[r].cells.size(); ++c) {
            const auto &cell = table.rows[r].cells[c];
            if (cell.rowspan <= 1) {
                continue;
            }
            std::size_t column = grid.columns;
            for (std::size_t col = 0; col < grid.columns; ++col) {
                if (col < grid.slots[r].size()) {
                    const auto &ref = grid.slots[r][col];
                    if (ref.valid && ref.row == r && ref.cell == c) {
                        column = col;
                        break;
                    }
                }
            }
            if (column == grid.columns) {
                continue;
            }
            const std::size_t last = column + static_cast<std::size_t>(std::max(cell.colspan, 1)) - 1;
            if (last + 1 != grid.columns) {
                return true;
            }
        }
    }
    return false;
}

} // namespace

int parse_span_value(std::string_view value) {
    trim_view(value);
    if (value.empty()) {
        return 1;
    }
    long long number = 0;
    bool saw_digit = false;
    for (const char c : value) {
        if (std::isdigit(static_cast<unsigned char>(c)) == 0) {
            break;
        }
        saw_digit = true;
        if (number < 1000) {
            number = number * 10 + (c - '0');
        }
    }
    if (!saw_digit || number <= 1) {
        return 1;
    }
    return static_cast<int>(std::min<long long>(number, 1000));
}

bool parse_line_label(std::string_view text, std::string &label, std::string &rest) {
    trim_view(text);
    const bool arrow = text.rfind(kArrow, 0) == 0;
    if (arrow) {
        text.remove_prefix(kArrow.size());
        trim_view(text);
    }
    std::size_t digits = 0;
    while (digits < text.size() && std::isdigit(static_cast<unsigned char>(text[digits])) != 0) {
        ++digits;
    }
    if (digits == 0) {
        return false;
    }
    label.assign(arrow ? kArrow : "");
    label.append(text.substr(0, digits));
    std::string_view remainder = text.substr(digits);
    trim_view(remainder);
    rest.assign(remainder);
    return true;
}

std::string format_line_range(std::string_view first, std::string_view last) {
    trim_view(first);
    trim_view(last);
    if (first.empty()) {
        return std::string(last);
    }
    if (last.empty() || first == last) {
        return std::string(first);
    }
    int first_number = 0;
    int last_number = 0;
    bool first_arrow = false;
    bool last_arrow = false;
    if (parse_number(first, first_number, first_arrow) && parse_number(last, last_number, last_arrow)) {
        std::string result;
        if (first_arrow) {
            result += kArrow;
        }
        result += std::to_string(first_number);
        if (last_number > first_number) {
            result += kEnDash;
            result += std::to_string(last_number);
        }
        return result;
    }
    std::string result(first);
    result += kEnDash;
    result += last;
    return result;
}

TableGrid build_table_grid(const TableShape &table) {
    TableGrid grid;
    const std::size_t row_count = table.rows.size();
    grid.slots.resize(row_count);
    grid.origin.resize(row_count);
    std::size_t columns = 0;
    for (std::size_t r = 0; r < row_count; ++r) {
        std::size_t col = 0;
        for (std::size_t c = 0; c < table.rows[r].cells.size(); ++c) {
            while (col < grid.slots[r].size() && grid.slots[r][col].valid) {
                ++col;
            }
            const int colspan = std::max(table.rows[r].cells[c].colspan, 1);
            const int rowspan = std::max(table.rows[r].cells[c].rowspan, 1);
            const std::size_t span_cols = static_cast<std::size_t>(colspan);
            const std::size_t span_rows = std::min(static_cast<std::size_t>(rowspan), row_count - r);
            const std::size_t end_col = col + span_cols;
            for (std::size_t dr = 0; dr < span_rows; ++dr) {
                auto &slots = grid.slots[r + dr];
                auto &origin = grid.origin[r + dr];
                if (slots.size() < end_col) {
                    slots.resize(end_col);
                    origin.resize(end_col);
                }
                for (std::size_t dc = 0; dc < span_cols; ++dc) {
                    if (!slots[col + dc].valid) {
                        slots[col + dc] = TableCellRef{r, c, true};
                        origin[col + dc] = dr == 0 && dc == 0;
                    }
                }
            }
            col = end_col;
            columns = std::max(columns, col);
        }
    }
    for (std::size_t r = 0; r < row_count; ++r) {
        grid.slots[r].resize(columns);
        grid.origin[r].resize(columns);
    }
    grid.columns = columns;
    return grid;
}

TableKind classify_table(const TableShape &table) {
    if (table.rows.empty()) {
        return TableKind::Data;
    }
    for (const auto &row : table.rows) {
        for (const auto &cell : row.cells) {
            if (cell.block_content) {
                return TableKind::Complex;
            }
        }
    }

    const TableGrid grid = build_table_grid(table);
    if (grid.columns == 0) {
        return TableKind::Data;
    }
    const std::size_t row_count = table.rows.size();
    const bool has_colspan = has_any_colspan(table);
    const bool has_rowspan = has_any_rowspan(table);

    if (table.header_row_count == 0 && grid.columns >= 2 && grid.columns <= 3 && !has_colspan &&
        !has_interior_rowspan(table, grid)) {
        std::size_t rows = 0;
        std::size_t labels = 0;
        std::size_t prose_rows = 0;
        std::size_t speaker_cells = 0;
        std::size_t speaker_colons = 0;
        for (const auto &row : table.rows) {
            if (row.cells.empty()) {
                continue;
            }
            ++rows;
            std::string label;
            std::string rest;
            if (parse_line_label(row.cells.front().text, label, rest)) {
                ++labels;
            }
            if (row.cells.back().text_length >= 24) {
                ++prose_rows;
            }
            if (grid.columns == 3 && row.cells.size() >= 2) {
                const std::string_view speaker = row.cells[1].text;
                if (!speaker.empty()) {
                    ++speaker_cells;
                    if (ends_with(speaker, ':')) {
                        ++speaker_colons;
                    }
                }
            }
        }
        bool speakers_look_right = true;
        if (grid.columns == 3 && speaker_cells > 0) {
            speakers_look_right = speaker_colons > 0 && speaker_colons * 10 >= speaker_cells * 8;
        }
        if (rows >= 2 && labels >= 2 && labels * 10 >= rows * 6 && prose_rows > 0 &&
            (caption_is_excerpt(table.caption) || speakers_look_right)) {
            return TableKind::Transcript;
        }
    }

    if (table.header_row_count == 0 && grid.columns == 2 && !has_colspan && !has_rowspan) {
        std::size_t rows = 0;
        std::size_t short_keys = 0;
        std::size_t long_values = 0;
        std::size_t prose_values = 0;
        for (const auto &row : table.rows) {
            if (row.cells.size() < 2) {
                continue;
            }
            ++rows;
            if (row.cells[0].text_length <= 48) {
                ++short_keys;
            }
            if (row.cells[1].text_length >= 24 || row.cells[1].block_content) {
                ++long_values;
            }
            if (row.cells[1].text_length > row.cells[0].text_length + 8) {
                ++prose_values;
            }
        }
        if (rows >= 2 && short_keys * 10 >= rows * 8 && long_values > 0 && prose_values > 0) {
            return TableKind::KeyValue;
        }
    }

    if (table.header_row_count > 0 && table.header_row_count < row_count && grid.columns >= 4) {
        auto header_text = [&](std::size_t column) -> std::string_view {
            for (std::size_t r = 0; r < table.header_row_count && r < table.rows.size(); ++r) {
                if (column >= grid.slots[r].size()) {
                    continue;
                }
                const std::string_view text = cell_text(table, grid.slots[r][column]);
                if (!text.empty()) {
                    return text;
                }
            }
            return {};
        };
        std::size_t leading = 0;
        while (leading < grid.columns && header_text(leading).empty()) {
            ++leading;
        }
        if (leading == 0) {
            leading = 1;
        }
        if (leading >= grid.columns) {
            leading = grid.columns - 1;
        }
        if (grid.columns - leading >= 3) {
            std::size_t data_cells = 0;
            std::size_t long_cells = 0;
            for (std::size_t r = table.header_row_count; r < row_count; ++r) {
                for (std::size_t col = leading; col < grid.columns; ++col) {
                    if (col >= grid.slots[r].size() || !grid.slots[r][col].valid || !grid.origin[r][col]) {
                        continue;
                    }
                    ++data_cells;
                    const auto &ref = grid.slots[r][col];
                    if (ref.row < table.rows.size() && ref.cell < table.rows[ref.row].cells.size() &&
                        table.rows[ref.row].cells[ref.cell].text_length >= 80) {
                        ++long_cells;
                    }
                }
            }
            std::size_t short_levels = 0;
            for (std::size_t col = leading; col < grid.columns; ++col) {
                const std::string_view text = header_text(col);
                if (!text.empty() && text.size() <= 12) {
                    ++short_levels;
                }
            }
            if (data_cells >= 6 && long_cells * 4 >= data_cells && short_levels >= 3) {
                return TableKind::Matrix;
            }
        }
    }

    return TableKind::Data;
}

} // namespace ce
