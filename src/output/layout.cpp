#include "layout.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace ce::layout {
namespace {

bool is_space_byte(unsigned char c) {
    return std::isspace(c) != 0;
}

bool is_ascii_digit(char c) {
    return c >= '0' && c <= '9';
}

std::string trimmed(std::string_view text) {
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && is_space_byte(static_cast<unsigned char>(text[begin]))) {
        ++begin;
    }
    while (end > begin && is_space_byte(static_cast<unsigned char>(text[end - 1]))) {
        --end;
    }
    return std::string(text.substr(begin, end - begin));
}

bool ends_with_opening_punctuation(std::string_view text) {
    if (text.empty()) {
        return false;
    }
    const char c = text.back();
    return c == '(' || c == '[' || c == '{' || c == '\'' || c == '"';
}

bool starts_with_closing_punctuation(std::string_view text) {
    if (text.empty()) {
        return false;
    }
    const char c = text.front();
    return c == ')' || c == ']' || c == '}' || c == ',' || c == '.' || c == ';' || c == ':' || c == '!' || c == '?' ||
           c == '%' || c == '\'' || c == '"';
}

bool same_style(const Line &a, const Line &b, double size_tolerance = 0.6) {
    return std::abs(a.font_size - b.font_size) <= size_tolerance && a.weight == b.weight && a.italic == b.italic &&
           a.family_id == b.family_id;
}

bool is_bullet_char(std::string_view text) {
    if (text.empty()) {
        return false;
    }
    const unsigned char c = static_cast<unsigned char>(text[0]);
    if (c == '-' || c == '*' || c == '+') {
        return text.size() == 1 || text[1] == ' ';
    }
    if (c == 0xE2 && text.size() >= 3) {
        const unsigned char b = static_cast<unsigned char>(text[1]);
        const unsigned char d = static_cast<unsigned char>(text[2]);
        if (b == 0x80 && (d == 0xA2 || d == 0xA3)) { // bullet, triangular bullet
            return true;
        }
        if (b == 0x96 && (d == 0xAA || d == 0xAB)) { // square bullets
            return true;
        }
        if (b == 0x81 && d == 0x83) { // hyphen bullet
            return true;
        }
    }
    if (c == 0xC2 && text.size() >= 2 && static_cast<unsigned char>(text[1]) == 0xB7) {
        return true; // middle dot
    }
    return false;
}

struct ListMarker {
    bool present = false;
    bool ordered = false;
    int number = 0;
    std::size_t length = 0;
};

ListMarker parse_list_marker(std::string_view text) {
    ListMarker marker;
    if (text.empty()) {
        return marker;
    }
    if (is_bullet_char(text)) {
        marker.present = true;
        marker.length = 1;
        if (static_cast<unsigned char>(text[0]) == 0xE2) {
            marker.length = 3;
        } else if (static_cast<unsigned char>(text[0]) == 0xC2) {
            marker.length = 2;
        }
        while (marker.length < text.size() && text[marker.length] == ' ') {
            ++marker.length;
        }
        return marker;
    }

    std::size_t i = 0;
    bool parenthesized = false;
    if (text[i] == '(') {
        parenthesized = true;
        ++i;
    }
    const std::size_t digits_start = i;
    while (i < text.size() && is_ascii_digit(text[i])) {
        ++i;
    }
    if (i == digits_start) {
        return marker;
    }
    int number = 0;
    for (std::size_t j = digits_start; j < i; ++j) {
        number = number * 10 + (text[j] - '0');
        if (number > 1000000) {
            return marker;
        }
    }
    if (parenthesized) {
        if (i >= text.size() || text[i] != ')') {
            return marker;
        }
        ++i;
    } else {
        if (i >= text.size() || (text[i] != '.' && text[i] != ')')) {
            return marker;
        }
        ++i;
    }
    if (i >= text.size() || text[i] != ' ') {
        return marker;
    }
    while (i < text.size() && text[i] == ' ') {
        ++i;
    }
    marker.present = true;
    marker.ordered = true;
    marker.number = number;
    marker.length = i;
    return marker;
}

bool is_page_number_token(std::string_view text) {
    const std::string value = trimmed(text);
    if (value.empty() || value.size() > 20) {
        return false;
    }
    bool all_digits = true;
    for (const char c : value) {
        if (!is_ascii_digit(c)) {
            all_digits = false;
            break;
        }
    }
    if (all_digits) {
        return true;
    }
    std::string lower;
    lower.reserve(value.size());
    for (const char c : value) {
        lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    if (lower.rfind("page ", 0) == 0) {
        bool digits = lower.size() > 5;
        for (std::size_t i = 5; i < lower.size(); ++i) {
            if (!is_ascii_digit(lower[i])) {
                digits = false;
                break;
            }
        }
        if (digits) {
            return true;
        }
    }
    if (lower.rfind("p. ", 0) == 0) {
        bool digits = lower.size() > 3;
        for (std::size_t i = 3; i < lower.size(); ++i) {
            if (!is_ascii_digit(lower[i])) {
                digits = false;
                break;
            }
        }
        if (digits) {
            return true;
        }
    }
    if (lower.size() >= 4 && lower.front() == '-' && lower.back() == '-') {
        return is_page_number_token(lower.substr(1, lower.size() - 2));
    }
    bool roman = !lower.empty() && lower.size() <= 8;
    for (const char c : lower) {
        if (c != 'i' && c != 'v' && c != 'x' && c != 'l' && c != 'c' && c != 'd' && c != 'm') {
            roman = false;
            break;
        }
    }
    return roman;
}

void append_piece(std::string &out, std::string_view piece, bool leading_space, bool trailing_space, double gap,
                  double font_size, std::string_view previous_text, bool &has_piece, bool &previous_trailing) {
    if (piece.empty()) {
        return;
    }
    bool need_space = false;
    if (has_piece) {
        if (previous_trailing || leading_space) {
            need_space = true;
        } else if (gap > std::max(1.0, 0.22 * font_size)) {
            need_space = true;
        } else if (ends_with_opening_punctuation(previous_text) || starts_with_closing_punctuation(piece)) {
            need_space = false;
        } else {
            need_space = true;
        }
    }
    if (need_space && !out.empty() && out.back() != ' ') {
        out.push_back(' ');
    }
    out += piece;
    has_piece = true;
    previous_trailing = trailing_space;
}

double line_step_for(const std::vector<Line> &lines, const Options &options) {
    std::vector<double> deltas;
    for (std::size_t i = 1; i < lines.size(); ++i) {
        const Line &previous = lines[i - 1];
        const Line &current = lines[i];
        const double delta = current.baseline - previous.baseline;
        if (delta > 0 && delta >= 0.5 * current.font_size && delta <= 3.0 * current.font_size &&
            same_style(previous, current) && std::abs(previous.x - current.x) <= 4.0) {
            deltas.push_back(delta);
        }
    }
    if (deltas.empty()) {
        return options.body_font_size * 1.3;
    }
    std::sort(deltas.begin(), deltas.end());
    const std::size_t index = deltas.size() >= 4 ? deltas.size() / 4 : 0;
    return deltas[index];
}

double max_chars_for(const std::vector<Line> &lines) {
    std::size_t maximum = 0;
    for (const auto &line : lines) {
        maximum = std::max(maximum, line.text.size());
    }
    return static_cast<double>(std::max<std::size_t>(maximum, 20));
}

int heading_level_for(const Line &line, const Options &options, double max_chars) {
    if (line.semantic_level > 0) {
        return std::clamp(line.semantic_level, 1, 6);
    }
    const double ratio = line.font_size / std::max(1.0, options.body_font_size);
    if (ratio >= 1.6) {
        return 1;
    }
    if (ratio >= 1.15) {
        return 2;
    }
    if (line.weight >= 600 && ratio >= 0.90 &&
        static_cast<double>(line.text.size()) <= std::max(40.0, max_chars * 0.65)) {
        return 3;
    }
    return 0;
}

bool is_heading(const std::vector<Line> &lines, std::size_t index, const Options &options, double max_chars,
                double step) {
    const Line &line = lines[index];
    const int level = heading_level_for(line, options, max_chars);
    if (level == 0 || line.text.empty()) {
        return false;
    }
    const bool same_before = index > 0 && same_style(lines[index - 1], line) &&
                             std::abs(lines[index - 1].x - line.x) <= 4.0 &&
                             line.baseline - lines[index - 1].baseline <= step * 1.2;
    const bool same_after = index + 1 < lines.size() && same_style(lines[index + 1], line) &&
                            std::abs(lines[index + 1].x - line.x) <= 4.0 &&
                            lines[index + 1].baseline - line.baseline <= step * 1.2;
    const double ratio = line.font_size / std::max(1.0, options.body_font_size);
    if (line.semantic_level == 0 && ratio < 1.15) {
        if (same_before || same_after) {
            // A short bold run inside a paragraph is usually emphasis.
            return false;
        }
    }
    return true;
}

bool paragraph_continues(const Line &previous, const Line &current, const Options &options, double step,
                         double max_chars) {
    if (!same_style(previous, current)) {
        return false;
    }
    if (std::abs(previous.x - current.x) > std::max(4.0, 0.5 * current.font_size)) {
        return false;
    }
    if (current.baseline - previous.baseline > step * 1.2) {
        return false;
    }
    if (previous.hard_break) {
        return false;
    }
    if (heading_level_for(current, options, max_chars) != 0) {
        return false;
    }
    if (parse_list_marker(current.text).present) {
        return false;
    }
    return true;
}

bool is_toc_page_token(std::string_view text) {
    const std::string value = trimmed(text);
    if (!is_page_number_token(value)) {
        return false;
    }
    bool all_digits = !value.empty();
    for (const char c : value) {
        if (!is_ascii_digit(c)) {
            all_digits = false;
            break;
        }
    }
    if (all_digits) {
        return true;
    }
    return value.size() >= 2;
}

bool trailing_page_number(const Line &line, std::string &left, std::string &page) {
    if (line.text_parts.size() >= 3) {
        const std::string first = trimmed(line.text_parts.front());
        if (first.empty() || first.size() > 4 || !is_page_number_token(first)) {
            return false;
        }
    }
    if (line.text_parts.size() >= 2) {
        page = trimmed(line.text_parts.back());
        if (!is_toc_page_token(page)) {
            return false;
        }
        for (std::size_t i = 0; i + 1 < line.text_parts.size(); ++i) {
            if (line.text_parts[i].empty()) {
                continue;
            }
            if (!left.empty()) {
                left.push_back(' ');
            }
            left += line.text_parts[i];
        }
        return !left.empty();
    }
    const std::string text = normalize_text(line.text);
    const auto space = text.rfind(' ');
    if (space == std::string::npos || space == 0) {
        return false;
    }
    page = trimmed(std::string_view(text).substr(space + 1));
    if (!is_toc_page_token(page)) {
        return false;
    }
    left = trimmed(std::string_view(text).substr(0, space));
    return !left.empty();
}

bool is_toc_row(const Line &line) {
    std::string left;
    std::string page;
    return trailing_page_number(line, left, page);
}

std::string toc_row_text(const Line &line) {
    std::string left;
    std::string page;
    if (!trailing_page_number(line, left, page)) {
        return {};
    }
    return left + " — " + page;
}

bool alignment_matches(const std::vector<Line> &lines, std::size_t begin, std::size_t end, double tolerance) {
    if (begin >= end) {
        return false;
    }
    const std::size_t columns = lines[begin].parts.size();
    for (std::size_t i = begin; i < end; ++i) {
        if (lines[i].parts.size() != columns || lines[i].part_x.size() != columns) {
            return false;
        }
    }
    for (std::size_t c = 0; c < columns; ++c) {
        const double reference = lines[begin].part_x[c];
        for (std::size_t i = begin + 1; i < end; ++i) {
            if (std::abs(lines[i].part_x[c] - reference) > tolerance) {
                return false;
            }
        }
    }
    return true;
}

std::size_t table_run_end(const std::vector<Line> &lines, std::size_t begin, double tolerance) {
    if (begin >= lines.size() || lines[begin].parts.size() < 2) {
        return begin;
    }
    std::size_t end = begin + 1;
    while (end < lines.size() && lines[end].parts.size() == lines[begin].parts.size()) {
        ++end;
    }
    if (end - begin < 3 || !alignment_matches(lines, begin, end, tolerance)) {
        return begin;
    }
    return end;
}

bool column_looks_like_index(const std::vector<Line> &lines, const Options &options) {
    if (lines.size() < 8) {
        return false;
    }
    const double maximum = max_chars_for(lines);
    std::size_t short_lines = 0;
    std::size_t numeric_lines = 0;
    for (const auto &line : lines) {
        if (static_cast<double>(line.text.size()) <= maximum * 0.9) {
            ++short_lines;
        }
        if (std::any_of(line.text.begin(), line.text.end(), [](char c) { return is_ascii_digit(c); })) {
            ++numeric_lines;
        }
    }
    if (numeric_lines >= lines.size() / 2) {
        return true;
    }
    const double step = line_step_for(lines, options);
    std::size_t gaps = 0;
    for (std::size_t i = 1; i < lines.size(); ++i) {
        if (lines[i].baseline - lines[i - 1].baseline > step * 1.25) {
            ++gaps;
        }
    }
    if (gaps > std::max<std::size_t>(1, lines.size() / 20)) {
        return false;
    }
    return short_lines >= lines.size() * 4 / 5;
}

} // namespace

std::string normalize_text(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    bool space = false;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const auto c = static_cast<unsigned char>(text[i]);
        if (c == 0xC2 && i + 1 < text.size() && static_cast<unsigned char>(text[i + 1]) == 0xA0) {
            space = true;
            ++i;
            continue;
        }
        if (is_space_byte(c)) {
            space = true;
            continue;
        }
        if (space && !out.empty()) {
            out.push_back(' ');
        }
        space = false;
        out.push_back(static_cast<char>(c));
    }
    return out;
}

bool looks_like_page_number(std::string_view text) {
    return is_page_number_token(text);
}

double estimated_width(const Span &span) {
    if (span.width > 0.0) {
        return span.width;
    }
    double width = 0.0;
    for (const unsigned char c : span.text) {
        if (c == ' ' || c == '\t') {
            width += 0.25 * span.font_size;
        } else if (c == 'i' || c == 'l' || c == '.' || c == ',' || c == ':' || c == ';' || c == '\'' || c == '|') {
            width += 0.28 * span.font_size;
        } else if (c == 'm' || c == 'w' || c == 'M' || c == 'W' || c == '@') {
            width += 0.82 * span.font_size;
        } else if (c >= 'A' && c <= 'Z') {
            width += 0.64 * span.font_size;
        } else if (is_ascii_digit(static_cast<char>(c))) {
            width += 0.5 * span.font_size;
        } else if (c >= 0x80) {
            width += 0.55 * span.font_size;
        } else {
            width += 0.5 * span.font_size;
        }
    }
    return width;
}

std::vector<Line> build_lines(const std::vector<Span> &spans, const Options &) {
    std::vector<std::size_t> order;
    order.reserve(spans.size());
    for (std::size_t i = 0; i < spans.size(); ++i) {
        if (!spans[i].text.empty() || !spans[i].markdown.empty()) {
            order.push_back(i);
        }
    }
    std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
        const Span &left = spans[a];
        const Span &right = spans[b];
        if (std::abs(left.baseline - right.baseline) > 0.01) {
            return left.baseline < right.baseline;
        }
        if (std::abs(left.x - right.x) > 0.01) {
            return left.x < right.x;
        }
        return left.order < right.order;
    });

    std::vector<Line> lines;
    std::size_t i = 0;
    while (i < order.size()) {
        std::size_t end = i + 1;
        const double baseline = spans[order[i]].baseline;
        while (end < order.size() && std::abs(spans[order[end]].baseline - baseline) <= 2.0) {
            ++end;
        }
        std::vector<std::size_t> group(order.begin() + static_cast<std::ptrdiff_t>(i),
                                       order.begin() + static_cast<std::ptrdiff_t>(end));
        std::sort(group.begin(), group.end(), [&](std::size_t a, std::size_t b) {
            if (std::abs(spans[a].x - spans[b].x) > 0.01) {
                return spans[a].x < spans[b].x;
            }
            return spans[a].order < spans[b].order;
        });

        Line line;
        line.spans = group;
        line.baseline = baseline;
        line.y = spans[group.front()].y;
        line.x = spans[group.front()].x;
        line.font_size = spans[group.front()].font_size;
        line.weight = spans[group.front()].weight;
        line.italic = spans[group.front()].italic;
        line.family_flags = spans[group.front()].family_flags;
        line.family_id = spans[group.front()].family_id;
        line.hard_break = false;
        line.verse_hint = false;
        line.semantic_level = 0;

        bool part_open = false;
        bool part_has_piece = false;
        bool previous_trailing = false;
        bool style_set = false;
        std::string part_text;
        std::string part_markdown;
        std::string previous_text;
        double part_x = 0.0;
        double previous_right = 0.0;
        std::size_t previous_index = 0;

        auto flush_part = [&]() {
            if (!part_open) {
                return;
            }
            line.parts.push_back(part_markdown);
            line.text_parts.push_back(part_text);
            line.part_x.push_back(part_x);
            if (!part_text.empty()) {
                line.text += (line.text.empty() ? "" : " ");
                line.text += part_text;
            }
            if (!part_markdown.empty()) {
                line.markdown += (line.markdown.empty() ? "" : " ");
                line.markdown += part_markdown;
            }
            part_open = false;
            part_has_piece = false;
            previous_trailing = false;
            part_text.clear();
            part_markdown.clear();
        };

        for (const std::size_t index : group) {
            const Span &span = spans[index];
            if (span.kind == SpanKind::Text) {
                if (!style_set) {
                    line.font_size = span.font_size;
                    line.weight = span.weight;
                    line.italic = span.italic;
                    line.family_flags = span.family_flags;
                    line.family_id = span.family_id;
                    style_set = true;
                }
            }
            line.hard_break = line.hard_break || span.hard_break;
            line.verse_hint = line.verse_hint || span.verse_hint;
            line.semantic_level = std::max(line.semantic_level, span.semantic_level);
            const double width = estimated_width(span);
            const double right = span.x + width;
            if (!part_open) {
                part_open = true;
                part_x = span.x;
                part_text = normalize_text(span.text);
                part_markdown = span.markdown;
                part_has_piece = !part_markdown.empty();
                previous_trailing = span.trailing_space;
                previous_text = part_text;
                previous_right = right;
                previous_index = index;
                line.right = std::max(line.right, right);
                continue;
            }
            const double max_font = std::max(spans[previous_index].font_size, span.font_size);
            const double gap = span.x - previous_right;
            if (gap > 3.0 * max_font) {
                flush_part();
                part_open = true;
                part_x = span.x;
                part_text = normalize_text(span.text);
                part_markdown = span.markdown;
                part_has_piece = !part_markdown.empty();
                previous_trailing = span.trailing_space;
                previous_text = part_text;
                previous_right = right;
                previous_index = index;
                line.right = std::max(line.right, right);
                continue;
            }
            append_piece(part_text, normalize_text(span.text), span.leading_space, span.trailing_space, gap, max_font,
                         previous_text, part_has_piece, previous_trailing);
            if (!span.markdown.empty()) {
                bool markdown_has_piece = !part_markdown.empty();
                bool markdown_trailing = false;
                append_piece(part_markdown, span.markdown, span.leading_space, span.trailing_space, gap, max_font,
                             previous_text, markdown_has_piece, markdown_trailing);
            }
            previous_trailing = span.trailing_space;
            previous_text = span.text;
            previous_right = right;
            previous_index = index;
            line.right = std::max(line.right, right);
        }
        flush_part();
        if (!line.text.empty() || !line.markdown.empty()) {
            lines.push_back(std::move(line));
        }
        i = end;
    }
    return lines;
}

ReadingOrder detect_reading_order(const std::vector<Span> &spans, const Options &options) {
    ReadingOrder result;
    std::vector<std::size_t> indices;
    for (std::size_t i = 0; i < spans.size(); ++i) {
        if (spans[i].kind != SpanKind::Rule && (!spans[i].text.empty() || !spans[i].markdown.empty())) {
            indices.push_back(i);
        }
    }
    if (indices.size() < 4) {
        return result;
    }
    std::vector<double> xs;
    xs.reserve(indices.size());
    for (const auto index : indices) {
        xs.push_back(spans[index].x);
    }
    std::sort(xs.begin(), xs.end());

    struct Cluster {
        std::vector<double> values;
    };
    std::vector<Cluster> clusters;
    for (const double x : xs) {
        if (!clusters.empty() && x - clusters.back().values.back() <= 1.5 * options.body_font_size) {
            clusters.back().values.push_back(x);
        } else {
            clusters.push_back(Cluster{{x}});
        }
    }
    const std::size_t minimum =
        std::max<std::size_t>(3, static_cast<std::size_t>(std::ceil(static_cast<double>(indices.size()) * 0.12)));
    std::vector<double> centers;
    for (const auto &cluster : clusters) {
        if (cluster.values.size() >= minimum) {
            centers.push_back(cluster.values[cluster.values.size() / 2]);
        }
    }
    if (centers.size() < 2) {
        return result;
    }

    // Reassign spans to the nearest surviving centre and recompute centres.
    std::vector<std::vector<double>> assigned(centers.size());
    for (const auto index : indices) {
        std::size_t best = 0;
        double best_distance = std::abs(spans[index].x - centers[0]);
        for (std::size_t c = 1; c < centers.size(); ++c) {
            const double distance = std::abs(spans[index].x - centers[c]);
            if (distance < best_distance) {
                best = c;
                best_distance = distance;
            }
        }
        assigned[best].push_back(spans[index].x);
    }
    centers.clear();
    for (const auto &values : assigned) {
        if (values.empty()) {
            continue;
        }
        centers.push_back(values[values.size() / 2]);
    }
    if (centers.size() < 2) {
        return result;
    }
    std::sort(centers.begin(), centers.end());

    std::vector<std::size_t> band(indices.size(), 0);
    for (std::size_t i = 0; i < indices.size(); ++i) {
        std::size_t best = 0;
        double best_distance = std::abs(spans[indices[i]].x - centers[0]);
        for (std::size_t c = 1; c < centers.size(); ++c) {
            const double distance = std::abs(spans[indices[i]].x - centers[c]);
            if (distance < best_distance) {
                best = c;
                best_distance = distance;
            }
        }
        band[i] = best;
    }
    struct BaselineBands {
        long key = 0;
        unsigned mask = 0;
    };
    std::vector<BaselineBands> rows;
    for (std::size_t i = 0; i < indices.size(); ++i) {
        const long key = std::lround(spans[indices[i]].baseline);
        auto it = std::find_if(rows.begin(), rows.end(), [&](const BaselineBands &row) { return row.key == key; });
        if (it == rows.end()) {
            rows.push_back(BaselineBands{key, static_cast<unsigned>(1U << band[i])});
        } else {
            it->mask |= static_cast<unsigned>(1U << band[i]);
        }
    }
    std::size_t multi = 0;
    for (const auto &row : rows) {
        if ((row.mask & (row.mask - 1U)) != 0U) {
            ++multi;
        }
    }
    const double ratio = rows.empty() ? 0.0 : static_cast<double>(multi) / static_cast<double>(rows.size());
    if (ratio >= 0.55) {
        result.mode = ReadingMode::Rows;
        return result;
    }
    result.mode = ReadingMode::Columns;
    result.columns = std::move(centers);
    return result;
}

std::vector<bool> furniture_mask(const std::vector<Line> &lines, std::size_t span_count, ReadingMode mode,
                                 const Options &options, FurnitureState &state) {
    std::vector<bool> keep(span_count, true);
    const double height = std::max(1.0, options.page_height);
    std::vector<unsigned char> kind(lines.size(), 0); // 1 page number, 2 small margin, 3 large margin
    std::vector<std::string> keys(lines.size());
    std::unordered_map<std::string, bool> page_large;

    for (std::size_t i = 0; i < lines.size(); ++i) {
        const Line &line = lines[i];
        const bool near_top = line.y <= 0.10 * height;
        const bool near_bottom = line.y + line.font_size >= 0.90 * height;
        const bool small = line.font_size <= options.body_font_size * 1.05;
        if (small && (near_top || near_bottom) && line.text_parts.size() <= 1 && is_page_number_token(line.text)) {
            kind[i] = 1;
            continue;
        }
        const bool header_zone = mode == ReadingMode::Columns
                                     ? (line.y <= 0.05 * height || line.y + line.font_size >= 0.95 * height)
                                     : (near_top || near_bottom);
        if (!header_zone || line.text.size() < 3 || line.text.size() > 120 || is_page_number_token(line.text)) {
            continue;
        }
        const std::string key = normalize_text(line.text);
        if (key.empty()) {
            continue;
        }
        keys[i] = key;
        kind[i] = small ? 2 : 3;
        if (!small) {
            page_large[key] = true;
        }
    }

    for (std::size_t i = 0; i < lines.size(); ++i) {
        bool drop = false;
        if (kind[i] == 1) {
            drop = true;
        } else if (kind[i] == 2) {
            const auto known = state.headers.find(keys[i]);
            if (page_large.count(keys[i]) != 0 || (known != state.headers.end() && known->second)) {
                drop = true;
            } else if (known == state.headers.end()) {
                state.headers.emplace(keys[i], false);
            } else {
                drop = true;
            }
        } else if (kind[i] == 3) {
            state.headers[keys[i]] = true;
        }
        if (drop) {
            for (const std::size_t index : lines[i].spans) {
                if (index < keep.size()) {
                    keep[index] = false;
                }
            }
        }
    }
    return keep;
}

bool is_title_page(const std::vector<Line> &lines, const Options &options) {
    if (lines.empty() || lines.size() > 12) {
        return false;
    }
    double largest = 0.0;
    for (const auto &line : lines) {
        largest = std::max(largest, line.font_size);
        if (line.text.size() > 80) {
            return false;
        }
        const double ratio = line.font_size / std::max(1.0, options.body_font_size);
        if (ratio >= 0.9 && ratio <= 1.12 && line.text.size() >= 20) {
            return false;
        }
    }
    return largest >= options.body_font_size * 1.4;
}

std::vector<Block> build_title_page(const std::vector<Line> &lines, const Options &options) {
    struct Group {
        std::string text;
        double font_size = 0.0;
        int weight = 400;
        bool italic = false;
        std::uint32_t family_id = 0;
        double x = 0.0;
        int semantic_level = 0;
    };
    std::vector<Group> groups;
    for (const auto &line : lines) {
        const std::string text = line.text.empty() ? line.markdown : line.text;
        if (text.empty()) {
            continue;
        }
        if (!groups.empty()) {
            Group &last = groups.back();
            const bool same_size = std::abs(last.font_size - line.font_size) <= 0.6;
            if (same_size && last.weight == line.weight && last.italic == line.italic &&
                last.family_id == line.family_id && std::abs(last.x - line.x) <= 4.0 &&
                last.semantic_level == line.semantic_level) {
                if (!last.text.empty()) {
                    last.text.push_back(' ');
                }
                last.text += text;
                continue;
            }
        }
        groups.push_back(
            Group{text, line.font_size, line.weight, line.italic, line.family_id, line.x, line.semantic_level});
    }
    std::vector<Block> blocks;
    for (std::size_t i = 0; i < groups.size(); ++i) {
        Block block;
        block.markdown = groups[i].text;
        if (groups[i].semantic_level > 0) {
            block.kind = BlockKind::Heading;
            block.level = std::clamp(groups[i].semantic_level, 1, 6);
        } else if (i == 0 && groups[i].font_size >= options.body_font_size * 1.35) {
            block.kind = BlockKind::Heading;
            block.level = 1;
        } else if (i == 1 && groups[i].font_size >= options.body_font_size * 1.2) {
            block.kind = BlockKind::Heading;
            block.level = 2;
        } else {
            block.kind = BlockKind::Paragraph;
        }
        blocks.push_back(std::move(block));
    }
    return blocks;
}

std::vector<Block> build_blocks(const std::vector<Line> &lines, ReadingMode mode, const Options &options) {
    if (mode == ReadingMode::Columns && column_looks_like_index(lines, options)) {
        return build_column_blocks(lines, options);
    }
    std::vector<Block> blocks;
    if (lines.empty()) {
        return blocks;
    }
    const double step = line_step_for(lines, options);
    const double max_chars = max_chars_for(lines);

    std::size_t i = 0;
    while (i < lines.size()) {
        const Line &line = lines[i];
        if (line.markdown.empty()) {
            ++i;
            continue;
        }

        if (mode == ReadingMode::Rows && is_toc_row(line)) {
            Block block;
            block.kind = BlockKind::ListItem;
            while (i < lines.size() && is_toc_row(lines[i])) {
                block.items.push_back(toc_row_text(lines[i]));
                ++i;
            }
            blocks.push_back(std::move(block));
            continue;
        }

        if (mode == ReadingMode::Rows) {
            const std::size_t end = table_run_end(lines, i, std::max(2.0, 0.3 * line.font_size));
            if (end > i) {
                Block block;
                block.kind = BlockKind::Table;
                block.header_row = lines[i].weight >= 600 || lines[i].semantic_level > 0;
                for (std::size_t row = i; row < end; ++row) {
                    if (row == i && block.header_row) {
                        block.cells.push_back(lines[row].text_parts);
                    } else {
                        block.cells.push_back(lines[row].parts);
                    }
                }
                blocks.push_back(std::move(block));
                i = end;
                continue;
            }
        }

        if (is_heading(lines, i, options, max_chars, step)) {
            Block block;
            block.kind = BlockKind::Heading;
            block.level = heading_level_for(line, options, max_chars);
            if (mode == ReadingMode::Rows && line.parts.size() <= 1 && block.level == 3 && line.semantic_level == 0) {
                // A bold one-cell row on a contents page is a chapter group,
                // not a subsection.
                block.level = 2;
            }
            block.markdown = line.text;
            blocks.push_back(std::move(block));
            ++i;
            continue;
        }

        if (parse_list_marker(line.text).present) {
            const ListMarker first_marker = parse_list_marker(line.text);
            Block block;
            block.kind = BlockKind::ListItem;
            block.ordered = first_marker.ordered;
            block.start = first_marker.ordered ? std::max(1, first_marker.number) : 1;
            while (i < lines.size()) {
                const ListMarker marker = parse_list_marker(lines[i].text);
                if (!marker.present || marker.ordered != block.ordered) {
                    break;
                }
                std::string item = lines[i].markdown;
                const auto space = item.find(' ');
                if (space != std::string::npos) {
                    item = trimmed(std::string_view(item).substr(space + 1));
                }
                std::size_t next = i + 1;
                while (next < lines.size()) {
                    const Line &continuation = lines[next];
                    if (parse_list_marker(continuation.text).present || !same_style(lines[i], continuation)) {
                        break;
                    }
                    if (continuation.x <= lines[i].x + std::max(4.0, 0.4 * continuation.font_size)) {
                        break;
                    }
                    if (continuation.baseline - lines[next - 1].baseline > step * 1.25) {
                        break;
                    }
                    if (!item.empty()) {
                        item.push_back(' ');
                    }
                    item += continuation.markdown;
                    ++next;
                }
                if (!item.empty()) {
                    block.items.push_back(std::move(item));
                }
                i = next;
            }
            if (!block.items.empty()) {
                blocks.push_back(std::move(block));
            }
            continue;
        }

        if (mode == ReadingMode::Single) {
            const bool hinted = line.verse_hint || line.hard_break;
            std::size_t end = i + 1;
            std::size_t gaps = 0;
            while (end < lines.size()) {
                const Line &candidate = lines[end];
                if (!same_style(line, candidate) || std::abs(line.x - candidate.x) > 4.0) {
                    break;
                }
                if (static_cast<double>(candidate.text.size()) > std::max(40.0, max_chars * 0.75)) {
                    break;
                }
                if (heading_level_for(candidate, options, max_chars) != 0 ||
                    parse_list_marker(candidate.text).present) {
                    break;
                }
                const double delta = candidate.baseline - lines[end - 1].baseline;
                if (delta > step * 3.0) {
                    break;
                }
                if (delta > step * 1.5) {
                    ++gaps;
                }
                ++end;
            }
            const std::size_t count = end - i;
            if ((count >= 4 && gaps >= 1) || (hinted && count >= 1)) {
                Block block;
                block.kind = BlockKind::Verse;
                double min_x = line.x;
                double max_x = line.x;
                for (std::size_t v = i; v < end; ++v) {
                    block.lines.push_back(lines[v].markdown);
                    min_x = std::min(min_x, lines[v].x);
                    max_x = std::max(max_x, lines[v].x);
                }
                block.code = (max_x - min_x) > 0.5 * line.font_size;
                blocks.push_back(std::move(block));
                i = end;
                continue;
            }
        }

        Block block;
        block.kind = BlockKind::Paragraph;
        block.markdown = line.markdown;
        std::size_t next = i + 1;
        while (next < lines.size() && paragraph_continues(lines[next - 1], lines[next], options, step, max_chars)) {
            if (mode == ReadingMode::Rows && (is_toc_row(lines[next]) || lines[next].parts.size() >= 2)) {
                break;
            }
            block.markdown.push_back(' ');
            block.markdown += lines[next].markdown;
            ++next;
        }
        blocks.push_back(std::move(block));
        i = next;
    }
    return blocks;
}

std::vector<Block> build_column_blocks(const std::vector<Line> &lines, const Options &options) {
    std::vector<Block> blocks;
    if (lines.empty()) {
        return blocks;
    }
    const double step = line_step_for(lines, options);
    const double max_chars = max_chars_for(lines);
    std::size_t i = 0;
    while (i < lines.size()) {
        const Line &line = lines[i];
        if (line.markdown.empty()) {
            ++i;
            continue;
        }
        if (is_heading(lines, i, options, max_chars, step)) {
            Block block;
            block.kind = BlockKind::Heading;
            block.level = heading_level_for(line, options, max_chars);
            block.markdown = line.text;
            blocks.push_back(std::move(block));
            ++i;
            continue;
        }
        Block block;
        block.kind = BlockKind::Paragraph;
        while (i < lines.size()) {
            const Line &entry_line = lines[i];
            if (entry_line.markdown.empty()) {
                ++i;
                continue;
            }
            if (is_heading(lines, i, options, max_chars, step)) {
                break;
            }
            std::string entry = entry_line.markdown;
            std::size_t next = i + 1;
            while (next < lines.size()) {
                const Line &continuation = lines[next];
                if (!same_style(entry_line, continuation)) {
                    break;
                }
                if (continuation.x <= entry_line.x + std::max(4.0, 0.4 * continuation.font_size)) {
                    break;
                }
                if (continuation.baseline - lines[next - 1].baseline > step * 1.2) {
                    break;
                }
                if (heading_level_for(continuation, options, max_chars) != 0) {
                    break;
                }
                entry.push_back(' ');
                entry += continuation.markdown;
                ++next;
            }
            if (!block.markdown.empty()) {
                block.markdown += "  \n";
            }
            block.markdown += entry;
            i = next;
        }
        if (!block.markdown.empty()) {
            blocks.push_back(std::move(block));
        }
    }
    return blocks;
}

} // namespace ce::layout
