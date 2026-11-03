#include "ce/markdown.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "ce/css.hpp"
#include "ce/error.hpp"
#include "ce/html.hpp"
#include "ce/url.hpp"

namespace ce {

namespace {

struct ImageMap {
    std::unordered_map<std::string, std::string> names;
    std::set<std::string> used;
};

struct ListState {
    bool ordered = false;
    int counter = 0;
};

std::string zero_pad(std::size_t value) {
    std::string text = std::to_string(value);
    while (text.size() < 6) {
        text.insert(text.begin(), '0');
    }
    return text;
}

ImageMap build_image_map(const Book &book) {
    ImageMap map;
    std::vector<const ManifestItem *> images;
    for (const auto &item : book.manifest) {
        if (is_image_media_type(item.media_type)) {
            images.push_back(&item);
        }
    }
    std::sort(images.begin(), images.end(),
              [](const ManifestItem *a, const ManifestItem *b) { return a->href < b->href; });
    std::size_t index = 0;
    for (const auto *item : images) {
        std::string extension = std::filesystem::path(item->href).extension().string();
        if (extension.empty()) {
            extension = ".bin";
        }
        map.names[item->href] = zero_pad(index++) + extension;
    }
    const std::string cover = book.cover_href();
    if (!cover.empty()) {
        map.used.insert(cover);
    }
    return map;
}

std::string collapse_ws(const std::string &text) {
    std::string out;
    bool space = false;
    for (const unsigned char c : text) {
        if (std::isspace(c) != 0) {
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

bool starts_with(const std::string &text, const char *prefix) {
    return text.rfind(prefix, 0) == 0;
}

std::string lower_ascii(std::string text) {
    for (auto &c : text) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return text;
}

bool markdown_escape_calibre(char c) {
    switch (c) {
    case '\\':
    case '`':
    case '*':
    case '_':
    case '{':
    case '}':
    case '[':
    case ']':
    case '(':
    case ')':
    case '#':
    case '+':
    case '!':
        return true;
    default:
        return false;
    }
}

std::string escape_markdown(const std::string &text, bool line_start, bool calibre) {
    std::string out;
    out.reserve(text.size() + 8);
    bool at_line_start = line_start;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (calibre) {
            if (markdown_escape_calibre(c)) {
                out.push_back('\\');
            }
            out.push_back(c);
            at_line_start = c == '\n';
            continue;
        }
        if (c == '\\' || c == '`' || c == '*' || c == '_' || c == '[' || c == ']' || c == '<' || c == '>') {
            out.push_back('\\');
            out.push_back(c);
            at_line_start = false;
            continue;
        }
        if (at_line_start && (c == '#' || c == '+' || c == '-')) {
            out.push_back('\\');
            out.push_back(c);
            at_line_start = false;
            continue;
        }
        if (c == '!' && i + 1 < text.size() && text[i + 1] == '[') {
            out.push_back('\\');
            out.push_back(c);
            at_line_start = false;
            continue;
        }
        out.push_back(c);
        at_line_start = c == '\n';
    }
    return out;
}

std::string escape_alt(const std::string &text) {
    std::string out;
    for (const char c : text) {
        if (c == '[' || c == ']') {
            out.push_back('\\');
        }
        out.push_back(c);
    }
    return out;
}

std::string format_url(const std::string &url) {
    std::string out;
    bool needs_angle = false;
    for (const char c : url) {
        if (c == ' ') {
            out += "%20";
            needs_angle = true;
        } else if (c == ')') {
            out += "%29";
            needs_angle = true;
        } else if (c == '(') {
            out += "%28";
            needs_angle = true;
        } else {
            out.push_back(c);
        }
    }
    if (needs_angle) {
        return "<" + out + ">";
    }
    return out;
}

std::string code_fence(const std::string &text, std::size_t minimum = 3) {
    std::size_t longest = 0;
    std::size_t current = 0;
    for (const char c : text) {
        if (c == '`') {
            ++current;
            longest = std::max(longest, current);
        } else {
            current = 0;
        }
    }
    return std::string(std::max(minimum, longest + 1), '`');
}

std::string language_from_class(const std::string &class_name) {
    std::size_t start = 0;
    while (start < class_name.size()) {
        auto end = class_name.find(' ', start);
        if (end == std::string::npos) {
            end = class_name.size();
        }
        const std::string token = class_name.substr(start, end - start);
        if (starts_with(token, "language-")) {
            return token.substr(9);
        }
        if (starts_with(token, "lang-")) {
            return token.substr(5);
        }
        start = end + 1;
    }
    return {};
}

bool media_allows_text(const std::string &media) {
    const auto lower = lower_ascii(media);
    if (lower.find("amzn-mobi") != std::string::npos) {
        return false;
    }
    if (lower.find("print") != std::string::npos && lower.find("screen") == std::string::npos &&
        lower.find("all") == std::string::npos) {
        return false;
    }
    return true;
}

void collect_elements(const HtmlDoc::Node &node, std::string_view tag, std::vector<HtmlDoc::Node> &out) {
    if (!node.valid()) {
        return;
    }
    if (node.is_element() && node.tag() == tag) {
        out.push_back(node);
    }
    for (auto child = node.first_child(); child.valid(); child = child.next_sibling()) {
        collect_elements(child, tag, out);
    }
}

void collect_text(const HtmlDoc::Node &node, std::string &out) {
    if (!node.valid()) {
        return;
    }
    if (node.is_text()) {
        out += node.text();
        return;
    }
    for (auto child = node.first_child(); child.valid(); child = child.next_sibling()) {
        collect_text(child, out);
    }
}

class Writer {
  public:
    Writer(const Book &book, const MarkdownOptions &options, const Log &log, ImageMap &images,
           const StyleResolver &resolver, bool plain)
        : book_(book), options_(options), log_(log), images_(images), resolver_(resolver), plain_(plain) {}

    void render_document(const HtmlDoc &document, const std::string &doc_href) {
        doc_href_ = doc_href;
        auto body = document.body();
        if (!body.valid()) {
            body = document.document_node();
        }
        if (!body.valid()) {
            return;
        }
        const auto style = resolver_.compute(body, resolver_.root_style());
        render_children(body, style);
        close_emphasis();
        ensure_blank_line();
    }

    [[nodiscard]] std::string take() {
        close_emphasis();
        tidy();
        return std::move(out_);
    }

  private:
    const Book &book_;
    const MarkdownOptions &options_;
    const Log &log_;
    ImageMap &images_;
    const StyleResolver &resolver_;
    bool plain_ = false;

    std::string out_;
    std::string doc_href_;
    bool line_start_ = true;
    bool bold_open_ = false;
    bool italic_open_ = false;
    bool suppress_emphasis_ = false;
    std::vector<ListState> lists_;

    void tidy() {
        std::string normalized;
        normalized.reserve(out_.size());
        std::size_t start = 0;
        while (start <= out_.size()) {
            auto end = out_.find('\n', start);
            if (end == std::string::npos) {
                end = out_.size();
            }
            const std::string line = out_.substr(start, end - start);
            bool blank = true;
            for (const unsigned char c : line) {
                if (std::isspace(c) == 0) {
                    blank = false;
                    break;
                }
            }
            if (!blank) {
                normalized += line;
            }
            normalized.push_back('\n');
            if (end == out_.size()) {
                break;
            }
            start = end + 1;
        }

        while (!normalized.empty() && normalized.front() == '\n') {
            normalized.erase(normalized.begin());
        }

        std::string result;
        result.reserve(normalized.size() + 2);
        int newlines = 0;
        for (const char c : normalized) {
            if (c == '\n') {
                ++newlines;
            } else {
                newlines = 0;
            }
            if (newlines <= 6) {
                result.push_back(c);
            }
        }
        while (!result.empty() && (result.back() == ' ' || result.back() == '\t')) {
            result.pop_back();
        }
        while (result.size() >= 2 && result[result.size() - 1] == '\n' && result[result.size() - 2] == '\n' &&
               result.size() > 2 && result[result.size() - 3] == '\n') {
            result.pop_back();
        }
        if (!result.empty() && result.back() != '\n') {
            result.push_back('\n');
        }
        if (!result.empty() && (result.size() < 2 || result[result.size() - 2] != '\n')) {
            result.push_back('\n');
        }
        out_ = std::move(result);
    }

    void trim_trailing_spaces() {
        while (!out_.empty() && (out_.back() == ' ' || out_.back() == '\t')) {
            out_.pop_back();
        }
    }

    void ensure_newline() {
        trim_trailing_spaces();
        if (!out_.empty() && out_.back() != '\n') {
            out_.push_back('\n');
        }
        line_start_ = true;
    }

    void ensure_blank_line() {
        trim_trailing_spaces();
        if (out_.empty()) {
            return;
        }
        if (out_.back() != '\n') {
            out_ += "\n\n";
        } else if (out_.size() < 2 || out_[out_.size() - 2] != '\n') {
            out_.push_back('\n');
        }
        line_start_ = true;
    }

    void close_emphasis() {
        if (italic_open_) {
            out_.push_back('*');
            italic_open_ = false;
        }
        if (bold_open_) {
            out_ += "**";
            bold_open_ = false;
        }
    }

    void sync_emphasis(const ComputedStyle &style) {
        if (plain_ || suppress_emphasis_) {
            close_emphasis();
            return;
        }
        const bool want_bold = style.bold();
        const bool want_italic = style.italic();
        if (want_bold && !bold_open_) {
            out_ += "**";
            bold_open_ = true;
        }
        if (want_italic && !italic_open_) {
            out_.push_back('*');
            italic_open_ = true;
        }
        if (!want_italic && italic_open_) {
            out_.push_back('*');
            italic_open_ = false;
        }
        if (!want_bold && bold_open_) {
            out_ += "**";
            bold_open_ = false;
        }
    }

    std::string clean_text(const std::string &text) const {
        std::string result;
        result.reserve(text.size());
        bool space = false;
        bool leading_space = false;
        for (const unsigned char c : text) {
            if (std::isspace(c) != 0) {
                if (result.empty()) {
                    leading_space = true;
                }
                space = true;
                continue;
            }
            if (space && !result.empty()) {
                result.push_back(' ');
            }
            space = false;
            result.push_back(static_cast<char>(c));
        }
        if (result.empty()) {
            return space ? " " : "";
        }
        if (leading_space) {
            result.insert(result.begin(), ' ');
        }
        if (space) {
            result.push_back(' ');
        }
        return result;
    }

    void write_text(std::string text, const ComputedStyle &style) {
        text = clean_text(text);
        if (text.empty()) {
            return;
        }
        if (line_start_) {
            while (!text.empty() && text.front() == ' ') {
                text.erase(text.begin());
            }
        } else if (!out_.empty() && out_.back() == ' ' && text.front() == ' ') {
            text.erase(text.begin());
        }
        if (text.empty()) {
            return;
        }
        sync_emphasis(style);
        if (plain_) {
            out_ += text;
        } else {
            out_ += escape_markdown(text, line_start_, !options_.gfm);
        }
        line_start_ = false;
    }

    void render_children(const HtmlDoc::Node &node, const ComputedStyle &style) {
        for (auto child = node.first_child(); child.valid(); child = child.next_sibling()) {
            render_node(child, style);
        }
    }

    void render_block(const HtmlDoc::Node &node, const ComputedStyle &style) {
        ensure_blank_line();
        add_margin_blank_lines(style.margin_top, style);
        render_children(node, style);
        close_emphasis();
        ensure_blank_line();
        add_margin_blank_lines(style.margin_bottom, style);
    }

    [[nodiscard]] int margin_blank_lines(const Length &length, const ComputedStyle &style) const {
        if (style.font_size_px <= 0.0) {
            return 0;
        }
        const double px = length.to_px(style.font_size_px, options_.base_font_size_px);
        const int ems = static_cast<int>(std::lround(px / style.font_size_px)) - 1;
        return std::clamp(ems, 0, 4);
    }

    void add_margin_blank_lines(const Length &length, const ComputedStyle &style) {
        const int count = margin_blank_lines(length, style);
        for (int i = 0; i < count; ++i) {
            out_ += "\n\n";
        }
        if (count > 0) {
            line_start_ = true;
        }
    }

    void render_heading(const HtmlDoc::Node &node, const ComputedStyle &style) {
        const std::string tag = node.tag();
        const int level = tag.size() == 2 ? tag[1] - '0' : 1;
        ensure_blank_line();
        close_emphasis();
        add_margin_blank_lines(style.margin_top, style);
        if (!plain_) {
            out_.append(static_cast<std::size_t>(std::clamp(level, 1, 6)), '#');
            out_.push_back(' ');
            line_start_ = false;
        }
        const bool was_suppressed = suppress_emphasis_;
        suppress_emphasis_ = true;
        render_children(node, style);
        suppress_emphasis_ = was_suppressed;
        close_emphasis();
        ensure_blank_line();
        add_margin_blank_lines(style.margin_bottom, style);
    }

    void render_blockquote(const HtmlDoc::Node &node, const ComputedStyle &style) {
        ensure_blank_line();
        close_emphasis();

        Writer inner(book_, options_, log_, images_, resolver_, plain_);
        inner.doc_href_ = doc_href_;
        inner.render_children(node, style);
        inner.close_emphasis();
        std::string content = inner.take();

        std::string prefixed;
        std::size_t start = 0;
        while (start <= content.size()) {
            auto end = content.find('\n', start);
            if (end == std::string::npos) {
                end = content.size();
            }
            const std::string line = content.substr(start, end - start);
            if (!line.empty()) {
                if (plain_) {
                    prefixed += "    ";
                } else {
                    prefixed += "> ";
                }
                prefixed += line;
            } else if (!plain_) {
                prefixed += ">";
            }
            prefixed.push_back('\n');
            if (end == content.size()) {
                break;
            }
            start = end + 1;
        }
        out_ += prefixed;
        line_start_ = true;
        ensure_blank_line();
    }

    void render_list(const HtmlDoc::Node &node, const ComputedStyle &style, bool ordered) {
        const bool top_level = lists_.empty();
        if (top_level) {
            ensure_blank_line();
        } else {
            ensure_newline();
        }
        int start = 1;
        if (ordered) {
            if (const auto attr = node.attr("start")) {
                try {
                    start = std::stoi(*attr);
                } catch (...) {
                    start = 1;
                }
            }
        }
        lists_.push_back(ListState{ordered, start - 1});
        for (auto child = node.first_child(); child.valid(); child = child.next_sibling()) {
            if (child.is_element() && child.tag() == "li") {
                const auto child_style = resolver_.compute(child, style);
                render_list_item(child, child_style);
            } else if (child.is_text()) {
                // Ignore whitespace between list items.
                const std::string text = clean_text(child.text());
                if (!text.empty()) {
                    write_text(text, style);
                }
            }
        }
        lists_.pop_back();
        if (top_level) {
            ensure_blank_line();
        } else {
            ensure_newline();
        }
    }

    void render_list_item(const HtmlDoc::Node &node, const ComputedStyle &style) {
        if (lists_.empty()) {
            lists_.push_back(ListState{false, 0});
        }
        ensure_newline();
        const std::size_t depth = lists_.size();
        if (!options_.gfm && !plain_) {
            out_.append(depth - 1, '\t');
        } else {
            out_.append((depth - 1) * (plain_ ? 2 : 4), ' ');
        }
        auto &list = lists_.back();
        if (list.ordered) {
            ++list.counter;
            out_ += std::to_string(list.counter);
            out_ += ". ";
        } else {
            out_ += plain_ ? "* " : (options_.gfm ? "- " : "+ ");
        }
        line_start_ = false;
        render_children(node, style);
        close_emphasis();
        ensure_newline();
    }

    void render_code(const HtmlDoc::Node &node) {
        std::string text;
        collect_text(node, text);
        text = clean_text(text);
        if (plain_) {
            out_ += text;
            line_start_ = false;
            return;
        }
        const std::string fence = code_fence(text, 1);
        out_ += fence;
        out_ += text;
        out_ += fence;
        line_start_ = false;
    }

    void render_pre(const HtmlDoc::Node &node) {
        ensure_blank_line();
        close_emphasis();
        std::string text = node.text_content();
        if (!text.empty() && text.back() == '\n') {
            text.pop_back();
        }
        if (plain_) {
            std::string indented;
            std::size_t start = 0;
            while (start <= text.size()) {
                auto end = text.find('\n', start);
                if (end == std::string::npos) {
                    end = text.size();
                }
                indented += "    ";
                indented += text.substr(start, end - start);
                indented.push_back('\n');
                if (end == text.size()) {
                    break;
                }
                start = end + 1;
            }
            out_ += indented;
        } else if (options_.gfm && options_.fenced_code) {
            const std::string fence = code_fence(text);
            std::string language;
            if (const auto class_attr = node.attr("class")) {
                language = language_from_class(*class_attr);
            }
            out_ += "\n";
            out_ += fence;
            out_ += language;
            out_.push_back('\n');
            out_ += text;
            if (out_.empty() || out_.back() != '\n') {
                out_.push_back('\n');
            }
            out_ += fence;
            out_ += "\n\n";
        } else {
            std::string indented;
            std::size_t start = 0;
            while (start <= text.size()) {
                auto end = text.find('\n', start);
                if (end == std::string::npos) {
                    end = text.size();
                }
                indented += "    ";
                indented += text.substr(start, end - start);
                indented.push_back('\n');
                if (end == text.size()) {
                    break;
                }
                start = end + 1;
            }
            out_ += indented;
            ensure_blank_line();
        }
        line_start_ = true;
    }

    void render_link(const HtmlDoc::Node &node, const ComputedStyle &style) {
        const auto href_attr = node.attr("href");
        bool keep = !plain_ && options_.keep_links && href_attr.has_value() && !href_attr->empty();
        if (keep) {
            keep = is_external_url(*href_attr);
        }
        if (!keep) {
            render_children(node, style);
            return;
        }
        out_.push_back('[');
        line_start_ = false;
        render_children(node, style);
        out_.push_back(']');
        out_.push_back('(');
        out_ += format_url(*href_attr);
        if (const auto title = node.attr("title"); title.has_value() && !title->empty()) {
            out_ += " \"";
            out_ += clean_text(*title);
            out_.push_back('"');
        }
        out_.push_back(')');
        line_start_ = false;
    }

    void render_image(const HtmlDoc::Node &node) {
        const auto src = node.attr("src");
        if (!src.has_value()) {
            return;
        }
        std::string alt;
        if (const auto alt_attr = node.attr("alt")) {
            alt = clean_text(*alt_attr);
        }
        std::string href = resolve_href(doc_href_, *src);
        std::string fragment;
        href = strip_fragment(href, fragment);
        const auto image_it = images_.names.find(href);
        if (!plain_ && options_.keep_images && image_it != images_.names.end()) {
            images_.used.insert(href);
            out_.push_back('!');
            if (options_.gfm || !alt.empty()) {
                out_.push_back('[');
                out_ += escape_alt(alt);
                out_.push_back(']');
            }
            out_.push_back('(');
            out_ += options_.image_prefix + "/" + image_it->second;
            if (const auto title = node.attr("title"); title.has_value() && !title->empty()) {
                out_ += " \"";
                out_ += clean_text(*title);
                out_.push_back('"');
            }
            out_.push_back(')');
            line_start_ = false;
            return;
        }
        if (options_.use_alt_text_for_images && !alt.empty()) {
            if (plain_) {
                out_ += alt;
            } else {
                out_ += escape_markdown(alt, line_start_, !options_.gfm);
            }
            line_start_ = false;
        }
    }

    void render_table(const HtmlDoc::Node &node) {
        ensure_blank_line();
        close_emphasis();
        std::vector<HtmlDoc::Node> rows;
        collect_elements(node, "tr", rows);
        if (rows.empty() || plain_ || !options_.gfm || !options_.tables) {
            render_children(node, ComputedStyle{});
            ensure_blank_line();
            return;
        }
        std::vector<std::vector<std::string>> cells;
        for (const auto &row : rows) {
            std::vector<std::string> row_cells;
            for (auto child = row.first_child(); child.valid(); child = child.next_sibling()) {
                if (!child.is_element()) {
                    continue;
                }
                const auto tag = child.tag();
                if (tag != "td" && tag != "th") {
                    continue;
                }
                if (child.has_attr("colspan") || child.has_attr("rowspan")) {
                    render_children(node, ComputedStyle{});
                    ensure_blank_line();
                    return;
                }
                std::string text;
                collect_text(child, text);
                text = collapse_ws(text);
                std::string escaped;
                for (const char c : text) {
                    if (c == '|') {
                        escaped += "\\|";
                    } else {
                        escaped.push_back(c);
                    }
                }
                row_cells.push_back(std::move(escaped));
            }
            if (!row_cells.empty()) {
                cells.push_back(std::move(row_cells));
            }
        }
        if (cells.empty()) {
            render_children(node, ComputedStyle{});
            ensure_blank_line();
            return;
        }
        const std::size_t columns = cells.front().size();
        for (std::size_t r = 0; r < cells.size(); ++r) {
            out_.push_back('|');
            for (std::size_t c = 0; c < columns; ++c) {
                out_.push_back(' ');
                if (c < cells[r].size()) {
                    out_ += cells[r][c];
                }
                out_ += " |";
            }
            out_.push_back('\n');
            if (r == 0) {
                out_.push_back('|');
                for (std::size_t c = 0; c < columns; ++c) {
                    out_ += " --- |";
                }
                out_.push_back('\n');
            }
        }
        line_start_ = true;
        ensure_blank_line();
    }

    void render_node(const HtmlDoc::Node &node, const ComputedStyle &parent_style) {
        if (!node.valid()) {
            return;
        }
        if (node.is_text()) {
            write_text(node.text(), parent_style);
            return;
        }
        if (!node.is_element()) {
            return;
        }
        const std::string tag = node.tag();
        const ComputedStyle style = resolver_.compute(node, parent_style);
        if (style.display == Display::None || style.visibility == Visibility::Hidden) {
            return;
        }

        if (tag == "h1" || tag == "h2" || tag == "h3" || tag == "h4" || tag == "h5" || tag == "h6") {
            render_heading(node, style);
        } else if (tag == "p" || tag == "div" || tag == "section" || tag == "article" || tag == "aside" ||
                   tag == "header" || tag == "footer" || tag == "nav" || tag == "main" || tag == "address" ||
                   tag == "center" || tag == "form" || tag == "fieldset" || tag == "legend" || tag == "figure" ||
                   tag == "figcaption" || tag == "dl" || tag == "dt" || tag == "dd") {
            render_block(node, style);
        } else if (tag == "blockquote") {
            render_blockquote(node, style);
        } else if (tag == "ul" || tag == "menu" || tag == "dir") {
            render_list(node, style, false);
        } else if (tag == "ol") {
            render_list(node, style, true);
        } else if (tag == "li") {
            render_list_item(node, style);
        } else if (tag == "pre") {
            render_pre(node);
        } else if (tag == "code" || tag == "kbd" || tag == "samp" || tag == "tt") {
            render_code(node);
        } else if (tag == "a") {
            render_link(node, style);
        } else if (tag == "img") {
            render_image(node);
        } else if (tag == "br") {
            out_ += plain_ ? "\n" : "  \n";
            line_start_ = true;
        } else if (tag == "hr") {
            ensure_blank_line();
            out_ += plain_ ? "---" : "* * *";
            ensure_blank_line();
        } else if (tag == "table") {
            render_table(node);
        } else if (tag == "del" || tag == "s" || tag == "strike") {
            if (!plain_ && options_.gfm) {
                out_ += "~~";
            }
            render_children(node, style);
            if (!plain_ && options_.gfm) {
                out_ += "~~";
            }
        } else if (tag == "q") {
            out_.push_back('"');
            render_children(node, style);
            out_.push_back('"');
        } else if (tag == "script" || tag == "style" || tag == "head" || tag == "title" || tag == "meta" ||
                   tag == "link" || tag == "base" || tag == "template" || tag == "noscript" || tag == "svg") {
            return;
        } else {
            render_children(node, style);
        }
    }
};

void add_document_styles(const Book &book, const HtmlDoc &document, const std::string &doc_href,
                         StyleResolver &resolver, const Log &log) {
    std::vector<HtmlDoc::Node> links;
    collect_elements(document.document_node(), "link", links);
    std::set<std::string> seen;
    for (const auto &link : links) {
        const auto rel = link.attr("rel");
        const auto href = link.attr("href");
        if (!rel.has_value() || !href.has_value()) {
            continue;
        }
        if (lower_ascii(*rel).find("stylesheet") == std::string::npos) {
            continue;
        }
        const std::string resolved = resolve_href(doc_href, *href);
        std::string fragment;
        const std::string clean = strip_fragment(resolved, fragment);
        if (!seen.insert(clean).second) {
            continue;
        }
        const auto *item = book.manifest_by_href(clean);
        if (item == nullptr || !is_css_media_type(item->media_type)) {
            log.debug("Missing stylesheet: " + clean);
            continue;
        }
        if (const auto media = link.attr("media"); media.has_value() && !media_allows_text(*media)) {
            continue;
        }
        try {
            resolver.add_stylesheet(item->text(), item->href);
        } catch (const std::exception &error) {
            log.warn(std::string("Cannot parse stylesheet ") + item->href + ": " + error.what());
        }
    }

    std::vector<HtmlDoc::Node> styles;
    collect_elements(document.document_node(), "style", styles);
    for (const auto &style_node : styles) {
        if (const auto media = style_node.attr("media"); media.has_value() && !media_allows_text(*media)) {
            continue;
        }
        try {
            resolver.add_stylesheet(style_node.text_content(), doc_href + "#style");
        } catch (const std::exception &error) {
            log.warn(std::string("Cannot parse inline stylesheet: ") + error.what());
        }
    }
}

std::string build_toc(const Book &book, bool plain, bool gfm);

RenderedText render_common(const Book &book, const MarkdownOptions &options, const Log &log, bool plain) {
    ImageMap images = build_image_map(book);
    RenderedText result;
    std::set<std::string> used = images.used;
    for (const auto &spine : book.spine) {
        if (spine.manifest_index >= book.manifest.size()) {
            continue;
        }
        const auto &item = book.manifest[spine.manifest_index];
        if (!is_html_media_type(item.media_type)) {
            continue;
        }
        log.debug("Converting " + item.href);
        HtmlDoc document;
        try {
            document.parse(decode_text(item.data));
        } catch (const std::exception &error) {
            log.warn(std::string("Cannot parse ") + item.href + ": " + error.what());
            continue;
        }
        StyleResolver resolver(options.base_font_size_px);
        add_document_styles(book, document, item.href, resolver, log);
        resolver.prepare(document);

        Writer writer(book, options, log, images, resolver, plain);
        writer.render_document(document, item.href);
        result.text += writer.take();
    }
    used.insert(images.used.begin(), images.used.end());
    const std::string cover = book.cover_href();
    if (!cover.empty() && images.names.find(cover) != images.names.end()) {
        used.insert(cover);
    }
    result.used_images.assign(used.begin(), used.end());
    if (options.inline_toc) {
        const std::string toc = build_toc(book, plain, options.gfm);
        if (!toc.empty()) {
            result.text = toc + result.text;
        }
    }
    return result;
}

std::vector<const ManifestItem *> sorted_images(const Book &book) {
    std::vector<const ManifestItem *> images;
    for (const auto &item : book.manifest) {
        if (is_image_media_type(item.media_type)) {
            images.push_back(&item);
        }
    }
    std::sort(images.begin(), images.end(),
              [](const ManifestItem *a, const ManifestItem *b) { return a->href < b->href; });
    return images;
}

void append_toc_entries(std::string &out, const std::vector<TocEntry> &entries, std::size_t depth, bool plain,
                        bool gfm) {
    for (const auto &entry : entries) {
        out.append(depth * (plain ? 2 : 4), ' ');
        out += plain ? "* " : "- ";
        if (plain) {
            out += entry.title;
        } else {
            out += escape_markdown(entry.title, false, !gfm);
        }
        out.push_back('\n');
        append_toc_entries(out, entry.children, depth + 1, plain, gfm);
    }
}

std::string build_toc(const Book &book, bool plain, bool gfm) {
    if (book.toc.empty()) {
        return {};
    }
    std::string out;
    out += plain ? "Table of Contents\n\n" : "# Table of Contents\n\n";
    append_toc_entries(out, book.toc, 0, plain, gfm);
    out.push_back('\n');
    return out;
}

} // namespace

RenderedText MarkdownRenderer::render(const Book &book, const MarkdownOptions &options, const Log &log) {
    return render_common(book, options, log, false);
}

RenderedText PlainTextRenderer::render(const Book &book, const MarkdownOptions &options, const Log &log) {
    MarkdownOptions plain = options;
    plain.keep_images = false;
    plain.keep_links = false;
    return render_common(book, plain, log, true);
}

std::vector<OutputImage> collect_images(const Book &book, const std::vector<std::string> &used_hrefs,
                                        const std::string &prefix) {
    std::set<std::string> used(used_hrefs.begin(), used_hrefs.end());
    const std::string cover = book.cover_href();
    if (!cover.empty()) {
        used.insert(cover);
    }
    std::vector<OutputImage> result;
    const auto images = sorted_images(book);
    std::size_t index = 0;
    for (const auto *item : images) {
        std::string extension = std::filesystem::path(item->href).extension().string();
        if (extension.empty()) {
            extension = ".bin";
        }
        const std::string name = zero_pad(index++) + extension;
        if (used.find(item->href) == used.end()) {
            continue;
        }
        if (item->data.empty()) {
            continue;
        }
        OutputImage image;
        image.href = item->href;
        image.name = prefix + "/" + name;
        image.data = item->data;
        result.push_back(std::move(image));
    }
    return result;
}

} // namespace ce
