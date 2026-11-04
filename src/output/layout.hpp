#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ce::layout {

// Pure geometry and text-flow helpers used by the fixed-layout renderer. This
// layer never touches the DOM: the Markdown writer builds spans, and these
// functions decide lines, reading order, blocks and page furniture.

enum class SpanKind : unsigned char { Text, Image, Rule };
enum class BlockKind : unsigned char { Paragraph, Heading, ListItem, Verse, Code, Image, Rule, Table };
enum class ReadingMode : unsigned char { Single, Rows, Columns };

struct Span {
    double x = 0.0;
    double y = 0.0; // top edge, used for ordering and margins
    double baseline = 0.0;
    double width = 0.0; // 0 when the source has no width
    double font_size = 16.0;
    int weight = 400;
    bool italic = false;
    unsigned char family_flags = 0;
    std::uint32_t family_id = 0;
    std::string text;     // normalized plain text, no surrounding whitespace
    std::string markdown; // rendered inline Markdown
    bool leading_space = false;
    bool trailing_space = false;
    bool hard_break = false;
    bool verse_hint = false;
    int semantic_level = 0;
    std::size_t order = 0;
    SpanKind kind = SpanKind::Text;
};

struct Line {
    std::vector<std::size_t> spans;
    std::vector<std::string> parts;      // x-separated cells, Markdown
    std::vector<std::string> text_parts; // x-separated cells, plain text
    std::vector<double> part_x;
    double x = 0.0;
    double y = 0.0;
    double baseline = 0.0;
    double right = 0.0;
    double font_size = 16.0;
    int weight = 400;
    bool italic = false;
    unsigned char family_flags = 0;
    std::uint32_t family_id = 0;
    std::string text;
    std::string markdown;
    bool hard_break = false;
    bool verse_hint = false;
    int semantic_level = 0;
};

struct Block {
    BlockKind kind = BlockKind::Paragraph;
    int level = 0;
    bool ordered = false;
    int start = 1;
    bool header_row = false;
    bool code = false; // verse with exact indentation
    std::string markdown;
    std::vector<std::string> lines;              // verse/code
    std::vector<std::string> items;              // list items
    std::vector<std::vector<std::string>> cells; // table cells
};

struct Options {
    double body_font_size = 16.0;
    double page_width = 0.0;
    double page_height = 0.0;
    double line_height_px = 0.0; // 0 means estimate from font size
};

struct ReadingOrder {
    ReadingMode mode = ReadingMode::Single;
    std::vector<double> columns; // band centres, ascending; empty unless Columns
};

struct FurnitureState {
    // value is true when a large margin title with this text has been seen.
    std::unordered_map<std::string, bool> headers;
};

[[nodiscard]] std::string normalize_text(std::string_view text);
[[nodiscard]] bool looks_like_page_number(std::string_view text);
[[nodiscard]] double estimated_width(const Span &span);

[[nodiscard]] std::vector<Line> build_lines(const std::vector<Span> &spans, const Options &options);
[[nodiscard]] ReadingOrder detect_reading_order(const std::vector<Span> &spans, const Options &options);
// Returns one flag per span. False means the span is page furniture and must be
// dropped before reconstruction.
[[nodiscard]] std::vector<bool> furniture_mask(const std::vector<Line> &lines, std::size_t span_count, ReadingMode mode,
                                               const Options &options, FurnitureState &state);

[[nodiscard]] bool is_title_page(const std::vector<Line> &lines, const Options &options);
[[nodiscard]] std::vector<Block> build_title_page(const std::vector<Line> &lines, const Options &options);
[[nodiscard]] std::vector<Block> build_blocks(const std::vector<Line> &lines, ReadingMode mode, const Options &options);
// Column flow keeps one entry per visual line. Continuation lines (a larger
// x offset) join the preceding entry; separate entries stay separate.
[[nodiscard]] std::vector<Block> build_column_blocks(const std::vector<Line> &lines, const Options &options);

} // namespace ce::layout
