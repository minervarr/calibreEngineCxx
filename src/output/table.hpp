#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace ce {

// A DOM-free view of one table. The renderer fills this from the HTML tree,
// then uses it to choose a Markdown representation and to expand spans.
struct TableCellShape {
    int colspan = 1;
    int rowspan = 1;
    bool header = false;
    bool block_content = false;
    std::size_t text_length = 0;
    // Collapsed visible text. Used for classification only; the final
    // Markdown is rendered from the live DOM node.
    std::string text;
};

struct TableRowShape {
    std::vector<TableCellShape> cells;
    bool header = false;
};

struct TableShape {
    std::string caption;
    std::vector<TableRowShape> rows;
    std::size_t header_row_count = 0;
};

enum class TableKind { Data, Transcript, KeyValue, Matrix, Complex };

struct TableCellRef {
    std::size_t row = 0;
    std::size_t cell = 0;
    bool valid = false;
};

// slots[row][column] points at the cell that owns that visual slot. A cell
// spanning rows or columns owns every slot it covers. origin[row][column] is
// true only for the cell's first slot.
struct TableGrid {
    std::size_t columns = 0;
    std::vector<std::vector<TableCellRef>> slots;
    std::vector<std::vector<bool>> origin;
};

// Returns at least 1. Non-numeric and non-positive values become 1; huge
// values are clamped so a malformed document cannot allocate an unbounded
// grid.
int parse_span_value(std::string_view value);

// Parses a conversation-analysis line label such as "12" or "->12 J:".
// `label` receives the optional arrow plus digits, `rest` the trimmed text
// after the digits (usually a speaker label). Returns false when the text does
// not begin with a line number.
bool parse_line_label(std::string_view text, std::string &label, std::string &rest);

// Formats the first/last line labels of one transcript turn. "1" + "4"
// becomes "1-4" (with a Unicode en dash); "->21" + "22" becomes "->21-22".
std::string format_line_range(std::string_view first, std::string_view last);

TableGrid build_table_grid(const TableShape &table);
TableKind classify_table(const TableShape &table);

} // namespace ce
