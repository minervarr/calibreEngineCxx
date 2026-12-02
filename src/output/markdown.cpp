#include "ce/markdown.hpp"

#include "layout.hpp"
#include "table.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "ce/css.hpp"
#include "ce/error.hpp"
#include "ce/html.hpp"
#include "ce/url.hpp"
#include "ce/xml.hpp"

namespace ce {

namespace {

struct ImageMap {
    // Archive-path keys only. An OPF-relative href can equal another image's
    // archive path, so href aliases must live in their own map.
    std::unordered_map<std::string, std::string> names;
    std::unordered_map<std::string, std::string> hrefs;
    std::unordered_map<std::string, std::string> by_href;
    std::set<std::string> used;
};

struct ListState {
    bool ordered = false;
    int counter = 0;
};

enum class InlineMark : unsigned char { Bold, Italic, Strike };

struct FootnoteState {
    std::unordered_map<std::string, std::size_t> numbers;
    std::unordered_map<std::string, std::string> contents;
    std::unordered_set<std::string> targets;
    std::unordered_set<std::string> referenced;
};

std::string zero_pad(std::size_t value) {
    std::string text = std::to_string(value);
    if (text.size() < 6) {
        text.insert(0, 6 - text.size(), '0');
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
        const std::string key = item->archive_path.empty() ? item->href : item->archive_path;
        const std::string name = zero_pad(index++) + extension;
        map.names[key] = name;
        map.hrefs[key] = item->href;
        map.by_href[item->href] = key;
    }
    const std::string cover = book.cover_href();
    if (!cover.empty() && map.by_href.find(cover) != map.by_href.end()) {
        map.used.insert(cover);
    }
    return map;
}

std::string collapse_ws(const std::string &text) {
    std::string out;
    out.reserve(text.size());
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

bool ascii_equal_ci(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

bool ascii_contains_ci(std::string_view text, std::string_view needle) {
    if (needle.empty()) {
        return true;
    }
    if (needle.size() > text.size()) {
        return false;
    }
    for (std::size_t i = 0; i + needle.size() <= text.size(); ++i) {
        if (ascii_equal_ci(text.substr(i, needle.size()), needle)) {
            return true;
        }
    }
    return false;
}

bool class_has_token_ci(std::string_view classes, std::string_view token) {
    std::size_t start = 0;
    while (start < classes.size()) {
        while (start < classes.size() && std::isspace(static_cast<unsigned char>(classes[start])) != 0) {
            ++start;
        }
        std::size_t end = start;
        while (end < classes.size() && std::isspace(static_cast<unsigned char>(classes[end])) == 0) {
            ++end;
        }
        if (end > start && ascii_equal_ci(classes.substr(start, end - start), token)) {
            return true;
        }
        start = end;
    }
    return false;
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

std::string escape_markdown(std::string_view text, bool line_start, bool calibre) {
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
        if (at_line_start && (c == '#' || c == '+' || c == '-' || c == '=')) {
            out.push_back('\\');
            out.push_back(c);
            at_line_start = false;
            continue;
        }
        if (at_line_start && std::isdigit(static_cast<unsigned char>(c)) != 0) {
            std::size_t end = i;
            while (end < text.size() && std::isdigit(static_cast<unsigned char>(text[end])) != 0) {
                ++end;
            }
            if (end < text.size() && (text[end] == '.' || text[end] == ')') &&
                (end + 1 == text.size() || std::isspace(static_cast<unsigned char>(text[end + 1])) != 0)) {
                out.append(text.data() + i, end - i);
                out.push_back('\\');
                out.push_back(text[end]);
                i = end;
                at_line_start = false;
                continue;
            }
        }
        if (c == '!' && i + 1 < text.size() && text[i + 1] == '[') {
            out.push_back('\\');
            out.push_back(c);
            at_line_start = false;
            continue;
        }
        if (c == '~' && i + 1 < text.size() && text[i + 1] == '~') {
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
        if (c == '[' || c == ']' || c == '*' || c == '_' || c == '\\') {
            out.push_back('\\');
        }
        out.push_back(c);
    }
    return out;
}

std::string escape_html_text(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (const char c : text) {
        if (c == '&') {
            out += "&amp;";
        } else if (c == '<') {
            out += "&lt;";
        } else if (c == '>') {
            out += "&gt;";
        } else {
            out.push_back(c);
        }
    }
    return out;
}

std::string escape_html_attr(const std::string &text) {
    std::string out;
    out.reserve(text.size());
    for (const char c : text) {
        if (c == '&') {
            out += "&amp;";
        } else if (c == '<') {
            out += "&lt;";
        } else if (c == '>') {
            out += "&gt;";
        } else if (c == '"') {
            out += "&quot;";
        } else {
            out.push_back(c);
        }
    }
    return out;
}

bool is_void_tag(std::string_view tag) {
    constexpr std::string_view tags[] = {"area",  "base", "br",   "col",   "embed",  "hr",    "img",
                                         "input", "link", "meta", "param", "source", "track", "wbr"};
    for (const auto candidate : tags) {
        if (ascii_equal_ci(tag, candidate)) {
            return true;
        }
    }
    return false;
}

bool is_raw_attribute_safe(const std::string &name, const std::string &value) {
    const bool event_handler = name.size() >= 2 && std::tolower(static_cast<unsigned char>(name[0])) == 'o' &&
                               std::tolower(static_cast<unsigned char>(name[1])) == 'n';
    if (event_handler || ascii_equal_ci(name, "style") || ascii_equal_ci(name, "srcdoc")) {
        return false;
    }
    if (ascii_equal_ci(name, "href") || ascii_equal_ci(name, "src") || ascii_equal_ci(name, "xlink:href")) {
        return !value.empty() && value[0] == '#';
    }
    return true;
}

bool has_visible_text(const HtmlDoc::Node &node) {
    if (!node.valid()) {
        return false;
    }
    if (node.is_element()) {
        const std::string_view tag = node.tag_view();
        if (tag == "title" || tag == "desc" || tag == "metadata" || tag == "script" || tag == "style") {
            return false;
        }
    }
    if (node.is_text()) {
        for (const unsigned char c : node.text_view()) {
            if (std::isspace(c) == 0) {
                return true;
            }
        }
        return false;
    }
    for (auto child = node.first_child(); child.valid(); child = child.next_sibling()) {
        if (has_visible_text(child)) {
            return true;
        }
    }
    return false;
}

bool text_has_visible_characters(std::string_view text) {
    for (std::size_t i = 0; i < text.size(); ++i) {
        const auto c = static_cast<unsigned char>(text[i]);
        if (c == 0xC2 && i + 1 < text.size() && static_cast<unsigned char>(text[i + 1]) == 0xA0) {
            ++i;
            continue;
        }
        if (c == 0xE2 && i + 2 < text.size() && static_cast<unsigned char>(text[i + 1]) == 0x80 &&
            (static_cast<unsigned char>(text[i + 2]) == 0x8B || static_cast<unsigned char>(text[i + 2]) == 0x8C ||
             static_cast<unsigned char>(text[i + 2]) == 0x8D)) {
            i += 2;
            continue;
        }
        if (std::isspace(c) == 0) {
            return true;
        }
    }
    return false;
}

// Cheap, style-independent check used to drop spacer paragraphs before they
// touch the output. A block that passes this check may still render to nothing
// because of visibility or a missing resource; the block renderer trims that
// case after the fact.
bool node_has_visible_content(const HtmlDoc::Node &node) {
    if (!node.valid()) {
        return false;
    }
    if (node.is_text()) {
        return text_has_visible_characters(node.text_view());
    }
    if (!node.is_element()) {
        return false;
    }
    const std::string_view tag = node.tag_view();
    if (tag == "script" || tag == "style" || tag == "head" || tag == "title" || tag == "meta" || tag == "link" ||
        tag == "base" || tag == "template" || tag == "noscript") {
        return false;
    }
    if (const auto type = node.attr_view("epub:type"); type.has_value() && ascii_contains_ci(*type, "pagebreak")) {
        return false;
    }
    if (tag == "br") {
        return false;
    }
    if (tag == "img" || tag == "hr" || tag == "math" || tag == "video" || tag == "audio") {
        return true;
    }
    if (tag == "svg") {
        return has_visible_text(node);
    }
    for (auto child = node.first_child(); child.valid(); child = child.next_sibling()) {
        if (node_has_visible_content(child)) {
            return true;
        }
    }
    return false;
}

bool node_has_text_content(const HtmlDoc::Node &node) {
    if (!node.valid()) {
        return false;
    }
    if (node.is_text()) {
        return text_has_visible_characters(node.text_view());
    }
    if (!node.is_element()) {
        return false;
    }
    if (node.tag_view() == "script" || node.tag_view() == "style") {
        return false;
    }
    for (auto child = node.first_child(); child.valid(); child = child.next_sibling()) {
        if (node_has_text_content(child)) {
            return true;
        }
    }
    return false;
}

bool node_has_hard_break(const HtmlDoc::Node &node) {
    if (!node.valid()) {
        return false;
    }
    if (node.is_element() && node.tag_view() == "br") {
        return true;
    }
    for (auto child = node.first_child(); child.valid(); child = child.next_sibling()) {
        if (node_has_hard_break(child)) {
            return true;
        }
    }
    return false;
}

bool verse_class_token(std::string_view token) {
    return ascii_equal_ci(token, "verse") || ascii_equal_ci(token, "poem") || ascii_equal_ci(token, "poetry") ||
           ascii_equal_ci(token, "line-block") || ascii_equal_ci(token, "stanza");
}

bool node_has_verse_signal(const HtmlDoc::Node &node, int depth) {
    if (!node.valid() || depth < 0) {
        return false;
    }
    if (node.is_element()) {
        if (const auto class_attr = node.attr_view("class"); class_attr.has_value()) {
            std::string_view classes = *class_attr;
            std::size_t start = 0;
            while (start < classes.size()) {
                while (start < classes.size() && std::isspace(static_cast<unsigned char>(classes[start])) != 0) {
                    ++start;
                }
                std::size_t end = start;
                while (end < classes.size() && std::isspace(static_cast<unsigned char>(classes[end])) == 0) {
                    ++end;
                }
                if (end > start && verse_class_token(classes.substr(start, end - start))) {
                    return true;
                }
                start = end;
            }
        }
        if (const auto type = node.attr_view("epub:type"); type.has_value()) {
            if (ascii_contains_ci(*type, "poem") || ascii_contains_ci(*type, "verse")) {
                return true;
            }
        }
        if (const auto role = node.attr_view("role"); role.has_value()) {
            if (ascii_equal_ci(*role, "doc-poem")) {
                return true;
            }
        }
    }
    return depth > 0 && node_has_verse_signal(node.parent(), depth - 1);
}

void serialize_raw_html(const HtmlDoc::Node &node, std::string &out) {
    if (!node.valid()) {
        return;
    }
    if (node.is_text()) {
        out += escape_html_text(node.text_view());
        return;
    }
    if (!node.is_element()) {
        return;
    }
    const std::string_view tag = node.tag_view();
    if (ascii_equal_ci(tag, "script") || ascii_equal_ci(tag, "style") || ascii_equal_ci(tag, "iframe") ||
        ascii_equal_ci(tag, "object") || ascii_equal_ci(tag, "embed")) {
        return;
    }
    out.push_back('<');
    out += tag;
    for (const auto &attribute : node.attributes()) {
        if (!is_raw_attribute_safe(attribute.name, attribute.value)) {
            continue;
        }
        out.push_back(' ');
        out += attribute.name;
        out += "=\"";
        out += escape_html_attr(attribute.value);
        out.push_back('"');
    }
    if (is_void_tag(tag)) {
        out += "/>";
        return;
    }
    out.push_back('>');
    for (auto child = node.first_child(); child.valid(); child = child.next_sibling()) {
        serialize_raw_html(child, out);
    }
    out += "</";
    out += tag;
    out.push_back('>');
}

std::string transform_text(std::string_view text, TextTransform transform) {
    std::string result(text);
    if (transform == TextTransform::None) {
        return result;
    }
    // `capitalize` starts a new word at whitespace and punctuation. An
    // apostrophe is word-internal, so "don't" becomes "Don't", not "Don'T".
    bool at_word_start = true;
    for (std::size_t i = 0; i < result.size(); ++i) {
        auto &c = result[i];
        const auto uc = static_cast<unsigned char>(c);
        if (uc == 0xE2 && i + 2 < result.size() && static_cast<unsigned char>(result[i + 1]) == 0x80 &&
            static_cast<unsigned char>(result[i + 2]) == 0x99) {
            // U+2019 RIGHT SINGLE QUOTATION MARK does not separate words.
            i += 2;
            continue;
        }
        if (std::isalpha(uc) == 0) {
            if (uc != '\'') {
                at_word_start = true;
            }
            continue;
        }
        if (transform == TextTransform::Uppercase) {
            c = static_cast<char>(std::toupper(uc));
        } else if (transform == TextTransform::Lowercase) {
            c = static_cast<char>(std::tolower(uc));
        } else if (at_word_start) {
            c = static_cast<char>(std::toupper(uc));
        }
        at_word_start = false;
    }
    return result;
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

void collect_table_rows(const HtmlDoc::Node &node, std::vector<HtmlDoc::Node> &out) {
    for (auto child = node.first_child(); child.valid(); child = child.next_sibling()) {
        if (!child.is_element()) {
            continue;
        }
        const auto tag = child.tag_view();
        if (tag == "tr") {
            out.push_back(child);
        } else if (tag == "thead" || tag == "tbody" || tag == "tfoot") {
            collect_table_rows(child, out);
        }
    }
}

bool row_is_header(const HtmlDoc::Node &row) {
    for (auto child = row.first_child(); child.valid(); child = child.next_sibling()) {
        if (child.is_element() && child.tag_view() == "th") {
            return true;
        }
    }
    const auto parent = row.parent();
    return parent.valid() && parent.is_element() && parent.tag_view() == "thead";
}

bool cell_has_block_content(const HtmlDoc::Node &node) {
    for (auto child = node.first_child(); child.valid(); child = child.next_sibling()) {
        if (!child.is_element()) {
            continue;
        }
        const auto tag = child.tag_view();
        if (tag == "pre" || tag == "table" || tag == "blockquote") {
            return true;
        }
        if (tag.size() == 2 && tag[0] == 'h' && tag[1] >= '1' && tag[1] <= '6') {
            return true;
        }
        if (cell_has_block_content(child)) {
            return true;
        }
    }
    return false;
}

void collect_text(const HtmlDoc::Node &node, std::string &out) {
    if (!node.valid()) {
        return;
    }
    if (node.is_text()) {
        out += node.text_view();
        return;
    }
    for (auto child = node.first_child(); child.valid(); child = child.next_sibling()) {
        collect_text(child, out);
    }
}

std::string cell_plain_text(const HtmlDoc::Node &cell) {
    std::string text;
    collect_text(cell, text);
    return collapse_ws(text);
}

TableShape make_table_shape(const std::vector<HtmlDoc::Node> &rows, std::size_t header_row_count, std::string caption) {
    TableShape shape;
    shape.caption = std::move(caption);
    shape.header_row_count = std::min(header_row_count, rows.size());
    shape.rows.reserve(rows.size());
    for (std::size_t r = 0; r < rows.size(); ++r) {
        TableRowShape row;
        row.header = r < shape.header_row_count;
        for (auto child = rows[r].first_child(); child.valid(); child = child.next_sibling()) {
            if (!child.is_element()) {
                continue;
            }
            const std::string_view tag = child.tag_view();
            if (tag != "td" && tag != "th") {
                continue;
            }
            TableCellShape cell;
            cell.header = tag == "th";
            if (const auto value = child.attr_view("colspan"); value.has_value()) {
                cell.colspan = parse_span_value(*value);
            }
            if (const auto value = child.attr_view("rowspan"); value.has_value()) {
                cell.rowspan = parse_span_value(*value);
            }
            cell.block_content = cell_has_block_content(child);
            cell.text = cell_plain_text(child);
            cell.text_length = cell.text.size();
            row.cells.push_back(std::move(cell));
        }
        shape.rows.push_back(std::move(row));
    }
    return shape;
}

std::vector<HtmlDoc::Node> table_row_cells(const HtmlDoc::Node &row) {
    std::vector<HtmlDoc::Node> cells;
    for (auto child = row.first_child(); child.valid(); child = child.next_sibling()) {
        if (!child.is_element()) {
            continue;
        }
        const std::string_view tag = child.tag_view();
        if (tag == "td" || tag == "th") {
            cells.push_back(child);
        }
    }
    return cells;
}

bool attr_contains(const HtmlDoc::Node &node, std::string_view name, std::string_view token) {
    const auto attr = node.attr_view(name);
    if (!attr.has_value()) {
        return false;
    }
    return ascii_contains_ci(*attr, token);
}

bool class_has_token(const HtmlDoc::Node &node, std::string_view token) {
    const auto attr = node.attr_view("class");
    if (!attr.has_value()) {
        return false;
    }
    return class_has_token_ci(*attr, token);
}

bool is_footnote_container(const HtmlDoc::Node &node) {
    return attr_contains(node, "epub:type", "footnote") || attr_contains(node, "epub:type", "endnote") ||
           attr_contains(node, "role", "doc-footnote") || attr_contains(node, "role", "doc-endnote") ||
           class_has_token(node, "footnote") || class_has_token(node, "endnote");
}

bool is_noteref(const HtmlDoc::Node &node) {
    return attr_contains(node, "epub:type", "noteref") || attr_contains(node, "role", "doc-noteref") ||
           attr_contains(node, "class", "noteref");
}

bool is_backlink(const HtmlDoc::Node &node) {
    return attr_contains(node, "epub:type", "backlink") || attr_contains(node, "role", "doc-backlink") ||
           attr_contains(node, "class", "backlink");
}

std::optional<std::string> footnote_key(const std::string &href, const std::string &doc_archive_path) {
    if (is_external_url(href)) {
        return std::nullopt;
    }
    const auto hash = href.find('#');
    if (hash == std::string::npos || hash + 1 >= href.size()) {
        return std::nullopt;
    }
    std::string document = href.substr(0, hash);
    if (document.empty()) {
        document = normalize_href_path(doc_archive_path);
    } else {
        std::string ignored;
        document = strip_fragment(resolve_href(doc_archive_path, document), ignored);
        document = normalize_href_path(document);
    }
    return document + "#" + percent_decode(href.substr(hash + 1));
}

class Writer {
  public:
    Writer(const Book &book, const MarkdownOptions &options, const Log &log, ImageMap &images,
           const StyleResolver &resolver, FootnoteState &footnotes, layout::FurnitureState &layout_state, bool plain)
        : book_(book), options_(options), log_(log), images_(images), resolver_(resolver), footnotes_(footnotes),
          layout_state_(layout_state), plain_(plain) {}

    void render_document(const HtmlDoc &document, const std::string &doc_href, const std::string &doc_archive_path) {
        out_.reserve(out_.size() + 16 * 1024);
        doc_archive_path_ = doc_archive_path.empty() ? doc_href : doc_archive_path;
        auto body = document.body();
        if (!body.valid()) {
            body = document.document_node();
        }
        if (!body.valid()) {
            return;
        }
        ComputedStyle root_style = resolver_.root_style();
        const auto html = document.document_node().find_first("html");
        if (html.valid()) {
            root_style = resolver_.compute(html, root_style);
        }
        if (root_style.display == Display::None) {
            return;
        }
        const auto style = resolver_.compute(body, root_style);
        body_font_size_px_ = style.font_size_px;
        root_font_size_px_ = root_style.font_size_px;
        if (is_layout_container(body, style, true)) {
            render_layout_container(body, style);
            close_inline();
            ensure_blank_line();
            return;
        }
        render_children(body, style);
        close_inline();
        ensure_blank_line();
    }

    [[nodiscard]] std::string take() {
        close_inline();
        tidy();
        return std::move(out_);
    }

  private:
    const Book &book_;
    const MarkdownOptions &options_;
    const Log &log_;
    ImageMap &images_;
    const StyleResolver &resolver_;
    FootnoteState &footnotes_;
    layout::FurnitureState &layout_state_;
    bool plain_ = false;

    std::string out_;
    std::string doc_archive_path_;
    double body_font_size_px_ = 16.0;
    double root_font_size_px_ = 16.0;
    bool line_start_ = true;
    std::vector<InlineMark> inline_marks_;
    bool suppress_emphasis_ = false;
    std::vector<ListState> lists_;
    int raw_html_depth_ = 0;
    bool in_footnote_ = false;

    double length_px(const Length &length, double font_size, double percentage_base) const {
        if (length.kind == LengthKind::Auto) {
            return 0.0;
        }
        if (length.kind == LengthKind::Percentage) {
            return length.value / 100.0 * percentage_base;
        }
        return length.to_px(font_size, root_font_size_px_);
    }

    double layout_line_height(const ComputedStyle &style) const {
        if (style.line_height.kind == LengthKind::Number) {
            return style.line_height.value * style.font_size_px;
        }
        if (style.line_height.kind == LengthKind::Percentage) {
            return style.line_height.value / 100.0 * style.font_size_px;
        }
        if (style.line_height.kind == LengthKind::Length) {
            return style.line_height.to_px(style.font_size_px, root_font_size_px_);
        }
        return style.font_size_px * 1.2;
    }

    bool node_contains_image(const HtmlDoc::Node &node) const {
        if (!node.valid()) {
            return false;
        }
        if (node.is_element() && node.tag_view() == "img") {
            return true;
        }
        for (auto child = node.first_child(); child.valid(); child = child.next_sibling()) {
            if (node_contains_image(child)) {
                return true;
            }
        }
        return false;
    }

    int semantic_level(const HtmlDoc::Node &node) const {
        if (!node.is_element()) {
            return 0;
        }
        const std::string_view tag = node.tag_view();
        if (tag.size() == 2 && tag[0] == 'h' && tag[1] >= '1' && tag[1] <= '6') {
            return tag[1] - '0';
        }
        return 0;
    }

    static std::string collapse_layout_spaces(std::string text) {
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

    std::string render_layout_inline(const HtmlDoc::Node &node, const ComputedStyle &style) {
        ComputedStyle layout_style = style;
        layout_style.white_space = WhiteSpace::Normal;
        Writer inner(book_, options_, log_, images_, resolver_, footnotes_, layout_state_, plain_);
        inner.doc_archive_path_ = doc_archive_path_;
        inner.in_footnote_ = in_footnote_;
        inner.render_children(node, layout_style);
        inner.close_inline();
        std::string text = inner.take();
        return collapse_layout_spaces(std::move(text));
    }

    bool is_layout_container(const HtmlDoc::Node &node, const ComputedStyle &style, bool body_context) const {
        if (!node.is_element()) {
            return false;
        }
        if (!body_context && style.position == Position::Static) {
            return false;
        }
        std::size_t absolute_children = 0;
        bool static_text = false;
        for (auto child = node.first_child(); child.valid(); child = child.next_sibling()) {
            if (!child.is_element()) {
                continue;
            }
            const auto child_style = resolver_.compute(child, style);
            if (child_style.display == Display::None || !node_has_visible_content(child)) {
                continue;
            }
            if (child_style.position == Position::Absolute || child_style.position == Position::Fixed) {
                ++absolute_children;
            } else if (node_has_text_content(child)) {
                static_text = true;
            }
        }
        const std::size_t minimum = book_.metadata.pre_paginated ? 1 : 3;
        if (absolute_children < minimum) {
            return false;
        }
        if (!book_.metadata.pre_paginated) {
            const bool explicit_box = style.width.kind != LengthKind::Auto && style.height.kind != LengthKind::Auto;
            return explicit_box && !static_text;
        }
        return true;
    }

    void emit_layout_block(const layout::Block &block) {
        switch (block.kind) {
        case layout::BlockKind::Heading: {
            if (block.markdown.empty()) {
                return;
            }
            ensure_blank_line();
            close_inline();
            if (!plain_) {
                out_.append(static_cast<std::size_t>(std::clamp(block.level, 1, 6)), '#');
                out_.push_back(' ');
            }
            out_ += block.markdown;
            ensure_blank_line();
            break;
        }
        case layout::BlockKind::Paragraph: {
            if (block.markdown.empty()) {
                return;
            }
            ensure_blank_line();
            out_ += block.markdown;
            ensure_blank_line();
            break;
        }
        case layout::BlockKind::ListItem: {
            if (block.items.empty()) {
                return;
            }
            ensure_blank_line();
            int number = std::max(1, block.start);
            for (const auto &item : block.items) {
                if (item.empty()) {
                    continue;
                }
                std::string marker;
                if (block.ordered) {
                    marker = std::to_string(number++) + ". ";
                } else if (plain_) {
                    marker = "* ";
                } else if (!options_.gfm) {
                    marker = "+ ";
                } else {
                    marker = "- ";
                }
                const std::size_t width = std::max<std::size_t>(plain_ ? 2 : 4, marker.size());
                std::string prefixed = indent_lines(item, marker, std::string(width, ' '));
                if (!prefixed.empty() && prefixed.back() == '\n') {
                    prefixed.pop_back();
                }
                out_ += prefixed;
                line_start_ = false;
                ensure_newline();
            }
            ensure_blank_line();
            break;
        }
        case layout::BlockKind::Verse:
        case layout::BlockKind::Code: {
            if (block.lines.empty()) {
                return;
            }
            ensure_blank_line();
            if (block.code) {
                std::string text;
                for (std::size_t i = 0; i < block.lines.size(); ++i) {
                    if (i != 0) {
                        text.push_back('\n');
                    }
                    text += block.lines[i];
                }
                if (plain_) {
                    out_ += text;
                } else {
                    const std::string fence = code_fence(text);
                    out_ += fence;
                    out_.push_back('\n');
                    out_ += text;
                    out_.push_back('\n');
                    out_ += fence;
                }
            } else {
                for (std::size_t i = 0; i < block.lines.size(); ++i) {
                    out_ += block.lines[i];
                    if (i + 1 < block.lines.size()) {
                        out_ += plain_ ? "\n" : "  \n";
                    }
                }
            }
            ensure_blank_line();
            break;
        }
        case layout::BlockKind::Table: {
            if (block.cells.empty()) {
                return;
            }
            ensure_blank_line();
            std::size_t columns = 0;
            for (const auto &row : block.cells) {
                columns = std::max(columns, row.size());
            }
            auto escape_cell = [](const std::string &cell) {
                std::string escaped;
                escaped.reserve(cell.size());
                for (const char c : cell) {
                    if (c == '|') {
                        escaped += "\\|";
                    } else {
                        escaped.push_back(c);
                    }
                }
                return escaped;
            };
            auto emit_row = [&](const std::vector<std::string> &row) {
                out_.push_back('|');
                for (std::size_t c = 0; c < columns; ++c) {
                    out_.push_back(' ');
                    if (c < row.size()) {
                        out_ += escape_cell(row[c]);
                    }
                    out_ += " |";
                }
                out_.push_back('\n');
            };
            if (block.header_row) {
                emit_row(block.cells.front());
                out_.push_back('|');
                for (std::size_t c = 0; c < columns; ++c) {
                    out_ += " --- |";
                }
                out_.push_back('\n');
                for (std::size_t r = 1; r < block.cells.size(); ++r) {
                    emit_row(block.cells[r]);
                }
            } else {
                std::vector<std::string> blank(columns);
                emit_row(blank);
                out_.push_back('|');
                for (std::size_t c = 0; c < columns; ++c) {
                    out_ += " --- |";
                }
                out_.push_back('\n');
                for (const auto &row : block.cells) {
                    emit_row(row);
                }
            }
            line_start_ = true;
            ensure_blank_line();
            break;
        }
        case layout::BlockKind::Image:
        case layout::BlockKind::Rule: {
            if (block.markdown.empty()) {
                return;
            }
            ensure_blank_line();
            out_ += block.markdown;
            ensure_blank_line();
            break;
        }
        }
    }

    void render_layout_container(const HtmlDoc::Node &node, const ComputedStyle &style) {
        const double container_width = length_px(style.width, style.font_size_px, 0.0);
        const double container_height = length_px(style.height, style.font_size_px, 0.0);

        // Non-positioned children are page furniture (the full-page image),
        // wrappers or pagebreak anchors. Render them before the text layer.
        for (auto child = node.first_child(); child.valid(); child = child.next_sibling()) {
            if (!child.is_element() || !node_has_visible_content(child)) {
                continue;
            }
            const auto child_style = resolver_.compute(child, style);
            if (child_style.display == Display::None || child_style.position == Position::Absolute ||
                child_style.position == Position::Fixed) {
                continue;
            }
            ensure_blank_line();
            render_node(child, style);
            close_inline();
            ensure_blank_line();
        }

        std::vector<layout::Span> spans;
        for (auto child = node.first_child(); child.valid(); child = child.next_sibling()) {
            if (!child.is_element() || !node_has_visible_content(child)) {
                continue;
            }
            const auto child_style = resolver_.compute(child, style);
            if (child_style.display == Display::None) {
                continue;
            }
            if (child_style.position != Position::Absolute && child_style.position != Position::Fixed) {
                continue;
            }
            std::string raw;
            collect_text(child, raw);
            const std::string plain = layout::normalize_text(raw);
            const std::string markdown = render_layout_inline(child, child_style);
            if (plain.empty() && markdown.empty()) {
                continue;
            }

            layout::Span span;
            span.order = spans.size();
            span.font_size = child_style.font_size_px;
            span.weight = child_style.effective_weight();
            span.italic = child_style.italic();
            span.family_flags = child_style.font_family_flags;
            span.family_id = child_style.font_family_id;
            span.semantic_level = semantic_level(child);
            span.verse_hint = node_has_verse_signal(child, 4);
            span.hard_break = node_has_hard_break(child);
            span.text = plain;
            span.markdown = markdown;
            span.leading_space = !raw.empty() && (std::isspace(static_cast<unsigned char>(raw.front())) != 0 ||
                                                  (raw.size() >= 2 && static_cast<unsigned char>(raw[0]) == 0xC2 &&
                                                   static_cast<unsigned char>(raw[1]) == 0xA0));
            span.trailing_space =
                !raw.empty() && (std::isspace(static_cast<unsigned char>(raw.back())) != 0 ||
                                 (raw.size() >= 2 && static_cast<unsigned char>(raw[raw.size() - 2]) == 0xC2 &&
                                  static_cast<unsigned char>(raw.back()) == 0xA0));

            const double line_height = layout_line_height(child_style);
            const double width = length_px(child_style.width, child_style.font_size_px, container_width);
            const double left = length_px(child_style.left, child_style.font_size_px, container_width);
            const double right = length_px(child_style.right, child_style.font_size_px, container_width);
            const double top = length_px(child_style.top, child_style.font_size_px, container_height);
            const double bottom = length_px(child_style.bottom, child_style.font_size_px, container_height);
            if (child_style.left.kind != LengthKind::Auto) {
                span.x = left;
            } else if (child_style.right.kind != LengthKind::Auto) {
                span.x = container_width - right - width;
            } else {
                span.x = 0.0;
            }
            if (child_style.top.kind != LengthKind::Auto) {
                span.y = top;
                span.baseline = top + line_height;
            } else if (child_style.bottom.kind != LengthKind::Auto && container_height > 0.0) {
                span.baseline = container_height - bottom;
                span.y = span.baseline - line_height;
            } else {
                span.y = 0.0;
                span.baseline = line_height;
            }
            span.width = width;

            if (!plain.empty()) {
                span.kind = layout::SpanKind::Text;
            } else if (node_contains_image(child)) {
                span.kind = layout::SpanKind::Image;
            } else if (child.tag_view() == "hr") {
                span.kind = layout::SpanKind::Rule;
            } else {
                span.kind = layout::SpanKind::Text;
            }
            spans.push_back(std::move(span));
        }

        if (spans.empty()) {
            return;
        }

        layout::Options layout_options;
        layout_options.body_font_size = body_font_size_px_ > 0.0 ? body_font_size_px_ : 16.0;
        layout_options.page_width = container_width;
        layout_options.page_height = container_height;
        if (layout_options.page_width <= 0.0) {
            for (const auto &span : spans) {
                layout_options.page_width = std::max(layout_options.page_width, span.x + layout::estimated_width(span));
            }
        }
        if (layout_options.page_height <= 0.0) {
            for (const auto &span : spans) {
                layout_options.page_height = std::max(layout_options.page_height, span.baseline + span.font_size);
            }
        }

        const layout::ReadingOrder reading = layout::detect_reading_order(spans, layout_options);
        const auto lines = layout::build_lines(spans, layout_options);
        auto keep = layout::furniture_mask(lines, spans.size(), reading.mode, layout_options, layout_state_);
        const double page_width = std::max(1.0, layout_options.page_width);
        const double page_height = std::max(1.0, layout_options.page_height);
        for (const auto &line : lines) {
            const bool near_top = line.y <= 0.10 * page_height;
            const bool near_bottom = line.y + line.font_size >= 0.90 * page_height;
            if (!near_top && !near_bottom) {
                continue;
            }
            for (const std::size_t index : line.spans) {
                if (index >= spans.size()) {
                    continue;
                }
                const auto &span = spans[index];
                if (span.font_size <= layout_options.body_font_size * 1.05 &&
                    layout::looks_like_page_number(span.text) &&
                    (span.x <= page_width * 0.15 || span.x >= page_width * 0.85)) {
                    keep[index] = false;
                }
            }
        }

        std::vector<layout::Span> kept;
        kept.reserve(spans.size());
        for (std::size_t index = 0; index < spans.size(); ++index) {
            if (index < keep.size() && keep[index]) {
                kept.push_back(spans[index]);
            }
        }
        if (kept.empty()) {
            return;
        }

        std::vector<layout::Block> blocks;
        const auto filtered_lines = layout::build_lines(kept, layout_options);
        if (reading.mode == layout::ReadingMode::Columns && reading.columns.size() >= 2) {
            std::vector<std::vector<layout::Span>> column_spans(reading.columns.size());
            for (const auto &line : filtered_lines) {
                for (const std::size_t index : line.spans) {
                    const auto &span = kept[index];
                    std::size_t best = 0;
                    double best_distance = std::abs(span.x - reading.columns[0]);
                    for (std::size_t c = 1; c < reading.columns.size(); ++c) {
                        const double distance = std::abs(span.x - reading.columns[c]);
                        if (distance < best_distance) {
                            best = c;
                            best_distance = distance;
                        }
                    }
                    column_spans[best].push_back(span);
                }
            }
            for (const auto &column : column_spans) {
                if (column.empty()) {
                    continue;
                }
                const auto column_lines = layout::build_lines(column, layout_options);
                auto column_blocks = layout::build_blocks(column_lines, layout::ReadingMode::Columns, layout_options);
                blocks.insert(blocks.end(), std::make_move_iterator(column_blocks.begin()),
                              std::make_move_iterator(column_blocks.end()));
            }
        } else {
            if (layout::is_title_page(filtered_lines, layout_options)) {
                blocks = layout::build_title_page(filtered_lines, layout_options);
            } else {
                blocks = layout::build_blocks(filtered_lines, reading.mode, layout_options);
            }
        }

        for (const auto &block : blocks) {
            if (block.kind == layout::BlockKind::Heading) {
                const std::string key = layout::normalize_text(block.markdown);
                if (!key.empty()) {
                    layout_state_.headers[key] = true;
                }
            }
            emit_layout_block(block);
        }
    }

    void tidy() {
        std::vector<std::string> lines;
        std::size_t start = 0;
        while (start <= out_.size()) {
            auto end = out_.find('\n', start);
            if (end == std::string::npos) {
                end = out_.size();
            }
            lines.push_back(out_.substr(start, end - start));
            if (end == out_.size()) {
                break;
            }
            start = end + 1;
        }

        std::vector<std::string> kept;
        bool in_fence = false;
        char fence_char = '\0';
        std::size_t fence_length = 0;
        bool previous_blank = false;
        for (const auto &line : lines) {
            std::size_t run = 0;
            while (run < line.size() && (line[run] == '`' || line[run] == '~')) {
                ++run;
            }
            const bool is_fence =
                run >= 3 && (line[0] == '`' || line[0] == '~') && (run == line.size() || line[run] == ' ');
            if (is_fence) {
                if (!in_fence) {
                    in_fence = true;
                    fence_char = line[0];
                    fence_length = run;
                } else if (line[0] == fence_char && run >= fence_length) {
                    in_fence = false;
                }
                kept.push_back(line);
                previous_blank = false;
                continue;
            }
            if (in_fence) {
                kept.push_back(line);
                continue;
            }

            bool blank = true;
            for (const unsigned char c : line) {
                if (std::isspace(c) == 0) {
                    blank = false;
                    break;
                }
            }
            if (blank) {
                if (!kept.empty() && !previous_blank) {
                    kept.emplace_back();
                    previous_blank = true;
                }
                continue;
            }
            kept.push_back(line);
            previous_blank = false;
        }

        while (!kept.empty() && kept.front().empty()) {
            kept.erase(kept.begin());
        }
        while (!kept.empty() && kept.back().empty()) {
            kept.pop_back();
        }
        if (kept.empty()) {
            out_.clear();
            return;
        }

        std::string result;
        for (std::size_t i = 0; i < kept.size(); ++i) {
            if (i != 0) {
                result.push_back('\n');
            }
            result += kept[i];
        }
        result += "\n\n";
        out_ = std::move(result);
    }

    std::size_t footnote_number(const std::string &key) {
        const auto existing = footnotes_.numbers.find(key);
        if (existing != footnotes_.numbers.end()) {
            return existing->second;
        }
        const std::size_t number = footnotes_.numbers.size() + 1;
        footnotes_.numbers[key] = number;
        return number;
    }

    void store_footnote(const HtmlDoc::Node &node, const ComputedStyle &style, const std::string &key) {
        if (footnotes_.contents.count(key) != 0) {
            return;
        }
        Writer inner(book_, options_, log_, images_, resolver_, footnotes_, layout_state_, plain_);
        inner.doc_archive_path_ = doc_archive_path_;
        inner.in_footnote_ = true;
        inner.render_children(node, style);
        inner.close_inline();
        footnotes_.contents[key] = inner.take();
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

    void close_delimiter(std::string_view delimiter) {
        std::size_t spaces = 0;
        while (!out_.empty() && out_.back() == ' ') {
            out_.pop_back();
            ++spaces;
        }
        out_ += delimiter;
        out_.append(spaces, ' ');
    }

    void close_inline() {
        while (!inline_marks_.empty()) {
            close_delimiter(marker(inline_marks_.back()));
            inline_marks_.pop_back();
        }
    }

    [[nodiscard]] std::size_t wanted_marks(const ComputedStyle &style, InlineMark (&marks)[3]) const {
        std::size_t count = 0;
        if (style.bold()) {
            marks[count++] = InlineMark::Bold;
        }
        if (style.italic()) {
            marks[count++] = InlineMark::Italic;
        }
        if (style.line_through && options_.gfm) {
            marks[count++] = InlineMark::Strike;
        }
        return count;
    }

    static std::string_view marker(InlineMark mark) {
        switch (mark) {
        case InlineMark::Bold:
            return "**";
        case InlineMark::Italic:
            return "*";
        case InlineMark::Strike:
            return "~~";
        }
        return {};
    }

    void sync_inline(const ComputedStyle &style) {
        if (plain_ || suppress_emphasis_) {
            close_inline();
            return;
        }
        InlineMark wanted[3];
        const std::size_t wanted_count = wanted_marks(style, wanted);
        if (wanted_count == inline_marks_.size() && std::equal(inline_marks_.begin(), inline_marks_.end(), wanted)) {
            return;
        }
        if (inline_marks_.size() < wanted_count && std::equal(inline_marks_.begin(), inline_marks_.end(), wanted)) {
            for (std::size_t i = inline_marks_.size(); i < wanted_count; ++i) {
                out_ += marker(wanted[i]);
                inline_marks_.push_back(wanted[i]);
            }
            return;
        }
        if (wanted_count < inline_marks_.size() && std::equal(wanted, wanted + wanted_count, inline_marks_.begin())) {
            while (inline_marks_.size() > wanted_count) {
                close_delimiter(marker(inline_marks_.back()));
                inline_marks_.pop_back();
            }
            return;
        }
        // A mark in the middle changed state. Close everything and reopen the
        // wanted set in canonical order so the delimiters stay balanced.
        close_inline();
        for (std::size_t i = 0; i < wanted_count; ++i) {
            out_ += marker(wanted[i]);
            inline_marks_.push_back(wanted[i]);
        }
    }

    std::string clean_text(std::string_view text) const {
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

    void write_preformatted_text(const std::string &text) {
        if (raw_html_depth_ > 0) {
            out_ += escape_html_text(text);
            line_start_ = !text.empty() && text.back() == '\n';
            return;
        }
        if (plain_) {
            out_ += text;
            line_start_ = !text.empty() && text.back() == '\n';
            return;
        }
        bool at_line_start = line_start_;
        bool previous_space = false;
        std::size_t i = 0;
        while (i < text.size()) {
            const char c = text[i];
            if (c == '\r') {
                ++i;
                continue;
            }
            if (c == '\n') {
                if (at_line_start) {
                    // Preserve empty lines.
                } else if (!options_.gfm) {
                    // Calibre mode uses plain newlines.
                } else if (out_.empty() || out_.back() != ' ') {
                    out_ += "  ";
                }
                out_.push_back('\n');
                at_line_start = true;
                previous_space = false;
                ++i;
                continue;
            }
            if (c == ' ' || c == '\t') {
                const int count = c == '\t' ? 4 : 1;
                for (int n = 0; n < count; ++n) {
                    if (at_line_start || previous_space) {
                        out_ += "&nbsp;";
                    } else {
                        out_.push_back(' ');
                    }
                    previous_space = true;
                }
                at_line_start = false;
                ++i;
                continue;
            }
            std::size_t end = i;
            while (end < text.size() && text[end] != ' ' && text[end] != '\t' && text[end] != '\n' &&
                   text[end] != '\r') {
                ++end;
            }
            out_ += escape_markdown(text.substr(i, end - i), at_line_start, !options_.gfm);
            at_line_start = false;
            previous_space = false;
            i = end;
        }
        line_start_ = at_line_start;
    }

    void write_pre_line_text(const std::string &text) {
        std::string normalized;
        std::size_t start = 0;
        while (start <= text.size()) {
            auto end = text.find('\n', start);
            if (end == std::string::npos) {
                end = text.size();
            }
            std::string line = clean_text(text.substr(start, end - start));
            while (!line.empty() && line.front() == ' ') {
                line.erase(line.begin());
            }
            while (!line.empty() && line.back() == ' ') {
                line.pop_back();
            }
            normalized += line;
            if (end == text.size()) {
                break;
            }
            normalized.push_back('\n');
            start = end + 1;
        }
        write_preformatted_text(normalized);
    }

    void write_text(std::string_view input, const ComputedStyle &style) {
        if (style.visibility == Visibility::Hidden) {
            return;
        }
        std::string transformed;
        std::string_view text = input;
        if (style.text_transform != TextTransform::None) {
            transformed = transform_text(text, style.text_transform);
            text = transformed;
        }
        if (style.white_space == WhiteSpace::Pre || style.white_space == WhiteSpace::PreWrap ||
            style.white_space == WhiteSpace::BreakSpaces) {
            write_preformatted_text(std::string(text));
            return;
        }
        if (style.white_space == WhiteSpace::PreLine) {
            write_pre_line_text(std::string(text));
            return;
        }
        const std::string cleaned = clean_text(text);
        text = cleaned;
        if (text.empty()) {
            return;
        }
        if (line_start_) {
            while (!text.empty() && text.front() == ' ') {
                text.remove_prefix(1);
            }
        } else if (!out_.empty() && out_.back() == ' ' && text.front() == ' ') {
            text.remove_prefix(1);
        }
        if (text.empty()) {
            return;
        }
        if (raw_html_depth_ > 0) {
            const bool raw_leading_space = text.front() == ' ';
            if (raw_leading_space) {
                text.remove_prefix(1);
            }
            const bool raw_trailing_space = !text.empty() && text.back() == ' ';
            if (raw_trailing_space) {
                text.remove_suffix(1);
            }
            if (text.empty()) {
                if (!out_.empty() && out_.back() != ' ') {
                    out_.push_back(' ');
                }
                line_start_ = false;
                return;
            }
            if (raw_leading_space) {
                if (!inline_marks_.empty()) {
                    close_inline();
                }
                out_.push_back(' ');
            }
            sync_inline(style);
            out_ += escape_html_text(text);
            if (raw_trailing_space) {
                if (!inline_marks_.empty()) {
                    close_inline();
                }
                out_.push_back(' ');
            }
            line_start_ = false;
            return;
        }

        const bool leading_space = text.front() == ' ';
        if (leading_space) {
            text.remove_prefix(1);
        }
        const bool trailing_space = !text.empty() && text.back() == ' ';
        if (trailing_space) {
            text.remove_suffix(1);
        }
        if (text.empty()) {
            if (!out_.empty() && out_.back() != ' ') {
                out_.push_back(' ');
            }
            line_start_ = false;
            return;
        }
        if (leading_space) {
            if (!inline_marks_.empty()) {
                close_inline();
            }
            out_.push_back(' ');
            line_start_ = false;
        }

        sync_inline(style);
        if (plain_) {
            out_ += text;
        } else {
            out_ += escape_markdown(text, line_start_, !options_.gfm);
        }
        if (trailing_space) {
            if (!inline_marks_.empty()) {
                close_inline();
            }
            out_.push_back(' ');
        }
        line_start_ = false;
    }

    void render_children(const HtmlDoc::Node &node, const ComputedStyle &style) {
        for (auto child = node.first_child(); child.valid(); child = child.next_sibling()) {
            render_node(child, style);
        }
    }

    void trim_block_edges(std::size_t start) {
        while (out_.size() >= start + 3 && out_.compare(start, 3, "  \n") == 0) {
            out_.erase(start, 3);
        }
        while (out_.size() > start && out_[start] == '\n') {
            out_.erase(start, 1);
        }
        while (out_.size() >= start + 3 && out_.compare(out_.size() - 3, 3, "  \n") == 0) {
            out_.resize(out_.size() - 3);
        }
        while (out_.size() > start && out_.back() == '\n') {
            out_.pop_back();
        }
        line_start_ = out_.empty() || out_.back() == '\n';
    }

    bool finish_block(std::size_t before, std::size_t start) {
        close_inline();
        trim_block_edges(start);
        if (out_.size() == start) {
            out_.resize(before);
            line_start_ = out_.empty() || out_.back() == '\n';
            return false;
        }
        ensure_blank_line();
        return true;
    }

    void render_block(const HtmlDoc::Node &node, const ComputedStyle &style) {
        if (!node_has_visible_content(node)) {
            return;
        }
        const std::size_t before = out_.size();
        ensure_blank_line();
        const std::size_t start = out_.size();
        render_children(node, style);
        finish_block(before, start);
    }

    void render_heading(const HtmlDoc::Node &node, const ComputedStyle &style) {
        if (!node_has_visible_content(node)) {
            return;
        }
        const std::size_t before = out_.size();
        ensure_blank_line();
        close_inline();
        const std::size_t start = out_.size();
        const std::string_view tag = node.tag_view();
        const int level = tag.size() == 2 ? tag[1] - '0' : 1;
        if (!plain_) {
            out_.append(static_cast<std::size_t>(std::clamp(level, 1, 6)), '#');
            out_.push_back(' ');
            line_start_ = false;
        }
        const bool was_suppressed = suppress_emphasis_;
        suppress_emphasis_ = true;
        render_children(node, style);
        suppress_emphasis_ = was_suppressed;
        finish_block(before, start);
    }

    void render_blockquote(const HtmlDoc::Node &node, const ComputedStyle &style) {
        if (!node_has_visible_content(node)) {
            return;
        }
        const std::size_t before = out_.size();
        ensure_blank_line();
        close_inline();

        Writer inner(book_, options_, log_, images_, resolver_, footnotes_, layout_state_, plain_);
        inner.doc_archive_path_ = doc_archive_path_;
        inner.in_footnote_ = in_footnote_;
        inner.render_children(node, style);
        inner.close_inline();
        std::string content = inner.take();
        while (!content.empty() && content.back() == '\n') {
            content.pop_back();
        }
        if (content.empty()) {
            out_.resize(before);
            line_start_ = out_.empty() || out_.back() == '\n';
            return;
        }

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
            if (end == content.size()) {
                break;
            }
            prefixed.push_back('\n');
            start = end + 1;
        }
        out_ += prefixed;
        line_start_ = false;
        ensure_blank_line();
    }

    void render_list(const HtmlDoc::Node &node, const ComputedStyle &style, bool ordered) {
        if (!node_has_visible_content(node)) {
            return;
        }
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
            if (child.is_element() && child.tag_view() == "li") {
                const auto child_style = resolver_.compute(child, style);
                render_list_item(child, child_style);
            } else if (child.is_text()) {
                // Ignore whitespace between list items.
                const std::string text = clean_text(child.text_view());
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

    static bool line_starts_list_marker(const std::string &content, std::size_t pos) {
        if (pos >= content.size()) {
            return false;
        }
        const char c = content[pos];
        if ((c == '-' || c == '*' || c == '+') && pos + 1 < content.size() && content[pos + 1] == ' ') {
            return true;
        }
        std::size_t end = pos;
        while (end < content.size() && std::isdigit(static_cast<unsigned char>(content[end])) != 0) {
            ++end;
        }
        return end > pos && end + 1 < content.size() && (content[end] == '.' || content[end] == ')') &&
               content[end + 1] == ' ';
    }

    static void tighten_nested_list(std::string &content) {
        std::size_t pos = content.find("\n\n");
        if (pos == std::string::npos) {
            return;
        }
        if (line_starts_list_marker(content, pos + 2)) {
            content.erase(pos, 1);
        }
    }

    static std::string indent_lines(const std::string &content, const std::string &first_prefix,
                                    const std::string &continuation_prefix) {
        std::string prefixed;
        std::size_t start = 0;
        bool first = true;
        while (start <= content.size()) {
            auto end = content.find('\n', start);
            if (end == std::string::npos) {
                end = content.size();
            }
            const std::string line = content.substr(start, end - start);
            if (line.empty()) {
                prefixed.push_back('\n');
            } else {
                prefixed += first ? first_prefix : continuation_prefix;
                prefixed += line;
                prefixed.push_back('\n');
            }
            first = false;
            if (end == content.size()) {
                break;
            }
            start = end + 1;
        }
        return prefixed;
    }

    void render_list_item(const HtmlDoc::Node &node, const ComputedStyle &style) {
        if (!node_has_visible_content(node)) {
            return;
        }
        if (lists_.empty()) {
            lists_.push_back(ListState{false, 0});
        }
        ensure_newline();
        const std::size_t depth = lists_.size();
        auto &list = lists_.back();
        const ListStyle marker_style = style.list_style;

        Writer inner(book_, options_, log_, images_, resolver_, footnotes_, layout_state_, plain_);
        inner.doc_archive_path_ = doc_archive_path_;
        inner.in_footnote_ = in_footnote_;
        inner.render_children(node, style);
        inner.close_inline();
        std::string content = inner.take();
        while (!content.empty() && content.back() == '\n') {
            content.pop_back();
        }
        if (content.empty()) {
            return;
        }
        tighten_nested_list(content);

        if (marker_style == ListStyle::None) {
            out_ += content;
            line_start_ = false;
            ensure_newline();
            return;
        }

        std::string indent;
        if (!options_.gfm && !plain_) {
            indent.assign(depth - 1, '\t');
        } else {
            indent.assign((depth - 1) * (plain_ ? 2 : 4), ' ');
        }

        std::string marker;
        if (list.ordered) {
            ++list.counter;
            marker = std::to_string(list.counter);
            marker += ". ";
        } else if (plain_) {
            marker = "* ";
        } else if (!options_.gfm) {
            marker = "+ ";
        } else if (marker_style == ListStyle::Circle) {
            marker = "* ";
        } else if (marker_style == ListStyle::Square) {
            marker = "+ ";
        } else {
            marker = "- ";
        }

        std::string continuation = indent;
        if (!options_.gfm && !plain_) {
            continuation += "\t";
        } else {
            const std::size_t marker_width = std::max<std::size_t>(plain_ ? 2 : 4, marker.size());
            continuation.append(marker_width, ' ');
        }

        std::string prefixed = indent_lines(content, indent + marker, continuation);
        if (!prefixed.empty() && prefixed.back() == '\n') {
            prefixed.pop_back();
        }
        out_ += prefixed;
        line_start_ = false;
        ensure_newline();
    }

    void render_code(const HtmlDoc::Node &node, const ComputedStyle &style) {
        sync_inline(style);
        std::string text;
        collect_text(node, text);
        text = clean_text(text);
        if (plain_) {
            out_ += text;
            line_start_ = false;
            return;
        }
        const std::string fence = code_fence(text, 1);
        const bool pad = !text.empty() && (text.front() == '`' || text.back() == '`');
        out_ += fence;
        if (pad) {
            out_.push_back(' ');
        }
        out_ += text;
        if (pad) {
            out_.push_back(' ');
        }
        out_ += fence;
        line_start_ = false;
    }

    void render_pre(const HtmlDoc::Node &node) {
        ensure_blank_line();
        close_inline();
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
        if (!plain_ && options_.gfm) {
            if (is_backlink(node)) {
                // The anchor is a navigation aid; its text is content. Keep
                // the text (reference authors, footnote bodies, table
                // captions) and drop only the link.
                render_children(node, style);
                return;
            }
            if (is_noteref(node)) {
                if (const auto href = node.attr("href"); href.has_value()) {
                    if (const auto key = footnote_key(*href, doc_archive_path_);
                        key.has_value() && footnotes_.targets.count(*key) != 0) {
                        out_ += "[^";
                        out_ += std::to_string(footnote_number(*key));
                        out_.push_back(']');
                        line_start_ = false;
                        return;
                    }
                }
            }
        }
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

    void render_image(const HtmlDoc::Node &node, const ComputedStyle &style) {
        sync_inline(style);
        const auto src = node.attr("src");
        if (!src.has_value()) {
            return;
        }
        std::string alt;
        if (const auto alt_attr = node.attr("alt")) {
            alt = clean_text(*alt_attr);
        }
        std::string href = resolve_href(doc_archive_path_, *src);
        std::string fragment;
        href = strip_fragment(href, fragment);
        const auto image_it = images_.names.find(href);
        if (!plain_ && options_.keep_images && image_it != images_.names.end()) {
            const auto href_it = images_.hrefs.find(href);
            images_.used.insert(href_it != images_.hrefs.end() ? href_it->second : href);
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
        } else if (!plain_ && options_.keep_images) {
            log_.warn("Missing image resource: " + href);
        }
    }

    std::string render_inline_text(const HtmlDoc::Node &node, const ComputedStyle &style, bool collapse_lines) {
        Writer inner(book_, options_, log_, images_, resolver_, footnotes_, layout_state_, plain_);
        inner.doc_archive_path_ = doc_archive_path_;
        inner.in_footnote_ = in_footnote_;
        inner.render_children(node, style);
        inner.close_inline();
        std::string text = inner.take();
        while (!text.empty() && (text.back() == '\n' || text.back() == ' ')) {
            text.pop_back();
        }
        while (!text.empty() && (text.front() == '\n' || text.front() == ' ')) {
            text.erase(text.begin());
        }
        if (collapse_lines) {
            std::string collapsed;
            bool space = false;
            for (const char c : text) {
                if (c == '\n' || c == '\t' || c == ' ') {
                    space = true;
                    continue;
                }
                if (space && !collapsed.empty()) {
                    collapsed.push_back(' ');
                }
                space = false;
                collapsed.push_back(c);
            }
            text = std::move(collapsed);
        }
        return text;
    }

    // A table cell cannot contain newlines in GFM. Render the cell as a
    // block, then turn each rendered line into a <br> so paragraph and list
    // boundaries survive instead of being flattened into spaces.
    std::string render_cell_text(const HtmlDoc::Node &cell, const ComputedStyle &style) {
        Writer inner(book_, options_, log_, images_, resolver_, footnotes_, layout_state_, plain_);
        inner.doc_archive_path_ = doc_archive_path_;
        inner.in_footnote_ = in_footnote_;
        inner.render_children(cell, style);
        inner.close_inline();
        const std::string text = inner.take();

        std::string result;
        std::size_t start = 0;
        while (start < text.size()) {
            auto end = text.find('\n', start);
            if (end == std::string::npos) {
                end = text.size();
            }
            std::string_view line(text.data() + start, end - start);
            while (!line.empty() && (line.front() == ' ' || line.front() == '\t' || line.front() == '\r')) {
                line.remove_prefix(1);
            }
            while (!line.empty() && (line.back() == ' ' || line.back() == '\t' || line.back() == '\r')) {
                line.remove_suffix(1);
            }
            if (!line.empty()) {
                if (!result.empty()) {
                    result += "<br>";
                }
                result.append(line);
            }
            start = end + 1;
        }
        return result;
    }

    // Render a cell as a block so a key/value table can keep a nested list or
    // several paragraphs instead of flattening them into <br> runs.
    std::string render_cell_block(const HtmlDoc::Node &cell, const ComputedStyle &style) {
        Writer inner(book_, options_, log_, images_, resolver_, footnotes_, layout_state_, plain_);
        inner.doc_archive_path_ = doc_archive_path_;
        inner.in_footnote_ = in_footnote_;
        inner.render_children(cell, style);
        inner.close_inline();
        return trim(inner.take());
    }

    static std::string escape_pipes(std::string text) {
        std::string escaped;
        escaped.reserve(text.size());
        for (const char c : text) {
            if (c == '|') {
                escaped += "\\|";
            } else {
                escaped.push_back(c);
            }
        }
        return escaped;
    }

    std::vector<std::string> combined_header_labels(const std::vector<std::vector<std::string>> &rendered,
                                                    const TableGrid &grid, std::size_t header_rows) const {
        std::vector<std::string> headers(grid.columns);
        for (std::size_t col = 0; col < grid.columns; ++col) {
            std::string combined;
            std::string previous;
            for (std::size_t r = 0; r < header_rows && r < grid.slots.size(); ++r) {
                if (col >= grid.slots[r].size()) {
                    continue;
                }
                const auto ref = grid.slots[r][col];
                if (!ref.valid || ref.row >= rendered.size() || ref.cell >= rendered[ref.row].size()) {
                    continue;
                }
                std::string text = trim(rendered[ref.row][ref.cell]);
                if (text.empty() || text == previous) {
                    continue;
                }
                if (!combined.empty()) {
                    combined += " \xE2\x80\x94 ";
                }
                combined += text;
                previous = std::move(text);
            }
            headers[col] = std::move(combined);
        }
        return headers;
    }

    bool render_data_table(const std::vector<HtmlDoc::Node> &rows, const TableShape &shape,
                           const ComputedStyle &style) {
        if (rows.empty()) {
            return false;
        }
        const TableGrid grid = build_table_grid(shape);
        if (grid.columns == 0) {
            return false;
        }
        std::vector<std::vector<HtmlDoc::Node>> row_cells(rows.size());
        std::vector<std::vector<std::string>> rendered(rows.size());
        for (std::size_t r = 0; r < rows.size(); ++r) {
            row_cells[r] = table_row_cells(rows[r]);
            rendered[r].reserve(row_cells[r].size());
            for (const auto &cell : row_cells[r]) {
                const auto cell_style = resolver_.compute(cell, style);
                rendered[r].push_back(render_cell_text(cell, cell_style));
            }
        }

        const auto headers = combined_header_labels(rendered, grid, shape.header_row_count);
        auto emit_row = [&](const std::vector<std::string> &values) {
            out_.push_back('|');
            for (std::size_t col = 0; col < grid.columns; ++col) {
                out_ += " ";
                if (col < values.size()) {
                    out_ += escape_pipes(values[col]);
                }
                out_ += " |";
            }
            out_.push_back('\n');
        };

        emit_row(headers);
        out_.push_back('|');
        for (std::size_t col = 0; col < grid.columns; ++col) {
            out_ += " --- |";
        }
        out_.push_back('\n');

        for (std::size_t r = shape.header_row_count; r < rows.size(); ++r) {
            std::vector<std::string> values(grid.columns);
            for (std::size_t col = 0; col < grid.columns; ++col) {
                if (col >= grid.slots[r].size() || !grid.slots[r][col].valid || !grid.origin[r][col]) {
                    continue;
                }
                const auto ref = grid.slots[r][col];
                if (ref.row < rendered.size() && ref.cell < rendered[ref.row].size()) {
                    values[col] = rendered[ref.row][ref.cell];
                }
            }
            emit_row(values);
        }
        return true;
    }

    bool render_transcript_table(const std::vector<HtmlDoc::Node> &rows, const TableShape &shape,
                                 const ComputedStyle &style) {
        struct TranscriptItem {
            std::string first_label;
            std::size_t last_row = 0;
            std::string speaker;
            std::string text;
        };

        if (rows.empty() || shape.rows.empty()) {
            return false;
        }
        const TableGrid grid = build_table_grid(shape);
        if (grid.columns < 2) {
            return false;
        }
        std::vector<std::vector<HtmlDoc::Node>> row_cells(rows.size());
        std::vector<std::vector<std::string>> rendered(rows.size());
        for (std::size_t r = 0; r < rows.size(); ++r) {
            row_cells[r] = table_row_cells(rows[r]);
            rendered[r].reserve(row_cells[r].size());
            for (const auto &cell : row_cells[r]) {
                const auto cell_style = resolver_.compute(cell, style);
                rendered[r].push_back(render_cell_text(cell, cell_style));
            }
        }

        std::vector<std::string> row_labels(rows.size());
        std::string last_label;
        for (std::size_t r = 0; r < shape.rows.size(); ++r) {
            if (shape.rows[r].cells.empty()) {
                row_labels[r] = last_label;
                continue;
            }
            std::string label;
            std::string rest;
            if (parse_line_label(shape.rows[r].cells[0].text, label, rest)) {
                last_label = label;
            }
            row_labels[r] = last_label;
        }

        std::vector<TranscriptItem> items;
        std::size_t covered_until = 0;
        bool has_current = false;
        TranscriptItem current;
        const std::size_t text_column = grid.columns - 1;

        for (std::size_t r = 0; r < rows.size(); ++r) {
            if (r < covered_until) {
                continue;
            }
            if (r >= shape.rows.size() || shape.rows[r].cells.empty()) {
                continue;
            }
            const std::string &label = row_labels[r];
            if (label.empty()) {
                continue;
            }
            std::string parsed_label;
            std::string rest;
            parse_line_label(shape.rows[r].cells[0].text, parsed_label, rest);
            std::string speaker = rest;
            bool speaker_column_is_speaker = false;
            if (grid.columns == 3 && shape.rows[r].cells.size() >= 2) {
                const std::string &cell_speaker = shape.rows[r].cells[1].text;
                speaker_column_is_speaker =
                    !cell_speaker.empty() && (cell_speaker.back() == ':' || cell_speaker.size() <= 12);
                if (speaker_column_is_speaker) {
                    speaker = cell_speaker;
                }
            }
            if (!speaker.empty() && speaker.back() != ':') {
                speaker.push_back(':');
            }

            std::size_t span_end = r;
            const bool has_text_slot = text_column < grid.slots[r].size();
            const auto text_ref = has_text_slot ? grid.slots[r][text_column] : TableCellRef{};
            if (text_ref.valid && text_ref.row < r) {
                continue;
            }
            if (text_ref.valid && text_ref.row < shape.rows.size() &&
                text_ref.cell < shape.rows[text_ref.row].cells.size()) {
                const auto &text_cell = shape.rows[text_ref.row].cells[text_ref.cell];
                span_end = r + static_cast<std::size_t>(std::max(text_cell.rowspan, 1)) - 1;
                if (span_end >= rows.size()) {
                    span_end = rows.size() - 1;
                }
            }
            std::string text;
            if (text_ref.valid && text_ref.row < rendered.size() && text_ref.cell < rendered[text_ref.row].size()) {
                text = rendered[text_ref.row][text_ref.cell];
            }
            if (text.empty() && !speaker_column_is_speaker && r < rendered.size() && rendered[r].size() >= 2) {
                text = rendered[r][1];
            }
            if (grid.columns == 3 && !speaker_column_is_speaker && r < rendered.size() && rendered[r].size() >= 2) {
                const std::string &alternate = rendered[r][1];
                if (!alternate.empty() && !text.empty() && alternate != text) {
                    text = alternate + "<br>" + text;
                }
            }

            if (!has_current) {
                if (text.empty() && speaker.empty()) {
                    covered_until = std::max(covered_until, span_end + 1);
                    continue;
                }
                current = TranscriptItem{label, span_end, speaker, text};
                has_current = true;
                covered_until = std::max(covered_until, span_end + 1);
                continue;
            }

            // A continuation row without a speaker belongs to the previous
            // turn. This is the common shape of CA transcripts: one utterance
            // is spread over several numbered lines, then translated.
            if (grid.columns == 3 && speaker.empty()) {
                if (!text.empty()) {
                    if (!current.text.empty()) {
                        current.text += "<br>";
                    }
                    current.text += text;
                }
                current.last_row = std::max(current.last_row, span_end);
                covered_until = std::max(covered_until, span_end + 1);
                continue;
            }

            items.push_back(std::move(current));
            current = TranscriptItem{label, span_end, speaker, text};
            has_current = true;
            covered_until = std::max(covered_until, span_end + 1);
        }
        if (has_current) {
            items.push_back(std::move(current));
        }

        bool emitted = false;
        for (const auto &item : items) {
            const std::string last = item.last_row < row_labels.size() ? row_labels[item.last_row] : item.first_label;
            const std::string range = format_line_range(item.first_label, last);
            if (range.empty()) {
                continue;
            }
            out_ += "- **";
            out_ += escape_markdown(range, false, !options_.gfm);
            if (!item.speaker.empty()) {
                out_ += " \xC2\xB7 ";
                out_ += escape_markdown(item.speaker, false, !options_.gfm);
            }
            out_ += "**";
            if (!item.text.empty()) {
                out_ += " ";
                out_ += item.text;
            }
            out_.push_back('\n');
            line_start_ = true;
            emitted = true;
        }
        return emitted;
    }

    bool render_key_value_table(const std::vector<HtmlDoc::Node> &rows, const ComputedStyle &style) {
        struct KeyValueItem {
            std::string key;
            std::string value;
        };
        std::vector<KeyValueItem> items;
        for (const auto &row : rows) {
            const auto cells = table_row_cells(row);
            if (cells.size() < 2) {
                continue;
            }
            const auto key_style = resolver_.compute(cells[0], style);
            const auto value_style = resolver_.compute(cells[1], style);
            std::string key = trim(render_inline_text(cells[0], key_style, true));
            std::string value = render_cell_block(cells[1], value_style);
            if (key.empty() && value.empty()) {
                continue;
            }
            items.push_back(KeyValueItem{std::move(key), std::move(value)});
        }
        if (items.empty()) {
            return false;
        }

        for (const auto &item : items) {
            if (item.value.empty()) {
                out_ += "- **";
                out_ += item.key;
                out_ += "**\n";
                continue;
            }
            if (item.value.find('\n') == std::string::npos) {
                out_ += "- ";
                if (!item.key.empty()) {
                    out_ += "**";
                    out_ += item.key;
                    out_ += "** \xE2\x80\x94 ";
                }
                out_ += item.value;
                out_.push_back('\n');
                continue;
            }

            out_ += "- ";
            if (!item.key.empty()) {
                out_ += "**";
                out_ += item.key;
                out_ += "**";
            }
            out_.push_back('\n');
            const bool starts_list = line_starts_list_marker(item.value, 0);
            if (!starts_list) {
                out_.push_back('\n');
            }
            out_ += indent_lines(item.value, starts_list ? "  " : "    ", starts_list ? "  " : "    ");
        }
        line_start_ = true;
        return true;
    }

    bool render_matrix_table(const std::vector<HtmlDoc::Node> &rows, const TableShape &shape,
                             const ComputedStyle &style) {
        const TableGrid grid = build_table_grid(shape);
        if (grid.columns < 4 || shape.header_row_count == 0 || shape.header_row_count >= rows.size()) {
            return false;
        }
        std::vector<std::vector<HtmlDoc::Node>> row_cells(rows.size());
        std::vector<std::vector<std::string>> rendered(rows.size());
        for (std::size_t r = 0; r < rows.size(); ++r) {
            row_cells[r] = table_row_cells(rows[r]);
            rendered[r].reserve(row_cells[r].size());
            for (const auto &cell : row_cells[r]) {
                const auto cell_style = resolver_.compute(cell, style);
                rendered[r].push_back(render_cell_text(cell, cell_style));
            }
        }
        const auto headers = combined_header_labels(rendered, grid, shape.header_row_count);

        std::size_t leading = 0;
        while (leading < grid.columns && trim(headers[leading]).empty()) {
            ++leading;
        }
        if (leading == 0) {
            leading = 1;
        }
        if (leading >= grid.columns) {
            leading = grid.columns - 1;
        }
        if (grid.columns - leading < 3) {
            return false;
        }

        std::vector<std::string> leading_names(leading);
        if (leading == 1) {
            leading_names[0] = "Category";
        } else if (leading == 2) {
            leading_names[0] = "Area";
            leading_names[1] = "Skill";
        } else {
            for (std::size_t i = 0; i < leading; ++i) {
                leading_names[i] = "Group " + std::to_string(i + 1);
            }
        }
        for (std::size_t i = 0; i < leading; ++i) {
            if (!trim(headers[i]).empty()) {
                leading_names[i] = headers[i];
            }
        }

        std::vector<std::string> level_labels(grid.columns - leading);
        for (std::size_t i = 0; i < level_labels.size(); ++i) {
            level_labels[i] = headers[leading + i];
        }

        auto emit_header = [&]() {
            out_.push_back('|');
            for (const auto &name : leading_names) {
                out_ += " ";
                out_ += escape_pipes(name);
                out_ += " |";
            }
            out_ += " Level | Descriptor |\n";
            out_.push_back('|');
            for (std::size_t i = 0; i < leading; ++i) {
                out_ += " --- |";
            }
            out_ += " --- | --- |\n";
        };

        struct MatrixRow {
            std::vector<std::string> leading;
            std::string level;
            std::string text;
        };
        std::vector<MatrixRow> matrix_rows;
        std::vector<std::string> carry(leading);
        for (std::size_t r = shape.header_row_count; r < rows.size(); ++r) {
            std::vector<std::string> lead(leading);
            for (std::size_t i = 0; i < leading; ++i) {
                std::string text;
                if (i < grid.slots[r].size() && grid.slots[r][i].valid) {
                    const auto ref = grid.slots[r][i];
                    if (ref.row < rendered.size() && ref.cell < rendered[ref.row].size()) {
                        text = trim(rendered[ref.row][ref.cell]);
                    }
                }
                if (!text.empty()) {
                    carry[i] = std::move(text);
                }
                lead[i] = carry[i];
            }
            for (std::size_t col = leading; col < grid.columns; ++col) {
                if (col >= grid.slots[r].size() || !grid.slots[r][col].valid || !grid.origin[r][col]) {
                    continue;
                }
                const auto ref = grid.slots[r][col];
                if (ref.row >= rendered.size() || ref.cell >= rendered[ref.row].size()) {
                    continue;
                }
                const std::string text = trim(rendered[ref.row][ref.cell]);
                if (text.empty()) {
                    continue;
                }
                matrix_rows.push_back(MatrixRow{lead, level_labels[col - leading], text});
            }
        }
        if (matrix_rows.empty()) {
            return false;
        }

        emit_header();
        for (const auto &row : matrix_rows) {
            out_.push_back('|');
            for (const auto &value : row.leading) {
                out_ += " ";
                out_ += escape_pipes(value);
                out_ += " |";
            }
            out_ += " ";
            out_ += escape_pipes(row.level);
            out_ += " | ";
            out_ += escape_pipes(row.text);
            out_ += " |\n";
        }
        return true;
    }

    void render_definition_list(const HtmlDoc::Node &node, const ComputedStyle &style) {
        if (!node_has_visible_content(node)) {
            return;
        }
        ensure_blank_line();
        bool saw_item = false;
        bool term_has_definition = false;
        for (auto child = node.first_child(); child.valid(); child = child.next_sibling()) {
            if (!child.is_element()) {
                continue;
            }
            const auto child_style = resolver_.compute(child, style);
            if (child.tag_view() == "dt") {
                if (term_has_definition) {
                    ensure_blank_line();
                    term_has_definition = false;
                }
                std::string text = render_inline_text(child, child_style, true);
                if (text.empty()) {
                    continue;
                }
                out_ += text;
                out_.push_back('\n');
                line_start_ = true;
                saw_item = true;
            } else if (child.tag_view() == "dd") {
                Writer inner(book_, options_, log_, images_, resolver_, footnotes_, layout_state_, plain_);
                inner.doc_archive_path_ = doc_archive_path_;
                inner.in_footnote_ = in_footnote_;
                inner.render_children(child, child_style);
                inner.close_inline();
                const std::string content = inner.take();
                const std::size_t content_start = content.find_first_not_of("\n ");
                if (content_start == std::string::npos) {
                    continue;
                }
                if (!saw_item) {
                    ensure_blank_line();
                }
                bool first_line = true;
                std::size_t start = 0;
                while (start < content.size()) {
                    auto end = content.find('\n', start);
                    if (end == std::string::npos) {
                        end = content.size();
                    }
                    const std::string line = content.substr(start, end - start);
                    if (line.empty()) {
                        out_.push_back('\n');
                    } else {
                        out_ += first_line ? (plain_ ? "    " : ": ") : "    ";
                        out_ += line;
                        out_.push_back('\n');
                        first_line = false;
                    }
                    if (end == content.size()) {
                        break;
                    }
                    start = end + 1;
                }
                line_start_ = true;
                term_has_definition = true;
                saw_item = true;
            }
        }
        ensure_blank_line();
    }

    void render_html_table(const HtmlDoc::Node &node) {
        ensure_blank_line();
        close_inline();
        out_ += "<table>\n";
        for (auto child = node.first_child(); child.valid(); child = child.next_sibling()) {
            if (child.is_element() && child.tag_view() == "caption") {
                std::string caption;
                for (auto part = child.first_child(); part.valid(); part = part.next_sibling()) {
                    serialize_raw_html(part, caption);
                }
                out_ += "<caption>";
                out_ += trim(std::move(caption));
                out_ += "</caption>\n";
            }
        }
        std::vector<HtmlDoc::Node> rows;
        collect_table_rows(node, rows);
        for (const auto &row : rows) {
            out_ += "<tr>";
            for (auto child = row.first_child(); child.valid(); child = child.next_sibling()) {
                if (!child.is_element()) {
                    continue;
                }
                const std::string_view tag = child.tag_view();
                if (tag != "td" && tag != "th") {
                    continue;
                }
                out_.push_back('<');
                out_ += tag;
                for (const char *name : {"colspan", "rowspan"}) {
                    const auto attr = child.attr(name);
                    if (!attr.has_value()) {
                        continue;
                    }
                    const int value = parse_span_value(*attr);
                    if (value > 1) {
                        out_ += " ";
                        out_ += name;
                        out_ += "=\"";
                        out_ += std::to_string(value);
                        out_ += "\"";
                    }
                }
                out_.push_back('>');
                std::string text;
                for (auto part = child.first_child(); part.valid(); part = part.next_sibling()) {
                    serialize_raw_html(part, text);
                }
                out_ += trim(std::move(text));
                out_ += "</";
                out_ += tag;
                out_.push_back('>');
            }
            out_ += "</tr>\n";
        }
        out_ += "</table>\n";
        line_start_ = true;
        ensure_blank_line();
    }

    void render_table(const HtmlDoc::Node &node, const ComputedStyle &style) {
        ensure_blank_line();
        close_inline();
        std::vector<HtmlDoc::Node> rows;
        collect_table_rows(node, rows);
        if (rows.empty() || plain_ || !options_.gfm || !options_.tables) {
            render_children(node, style);
            ensure_blank_line();
            return;
        }

        std::string caption_plain;
        std::string caption;
        for (auto child = node.first_child(); child.valid(); child = child.next_sibling()) {
            if (!child.is_element() || child.tag_view() != "caption") {
                continue;
            }
            caption_plain = cell_plain_text(child);
            const auto caption_style = resolver_.compute(child, style);
            if (caption_style.display != Display::None) {
                caption = render_inline_text(child, caption_style, true);
            }
            break;
        }

        std::size_t header_row_count = 0;
        for (const auto &row : rows) {
            if (!row_is_header(row)) {
                break;
            }
            ++header_row_count;
        }
        const TableShape shape = make_table_shape(rows, header_row_count, caption_plain);
        const TableKind kind = classify_table(shape);
        if (kind == TableKind::Complex) {
            render_html_table(node);
            return;
        }

        if (!caption.empty()) {
            out_ += caption;
            ensure_blank_line();
        }

        bool rendered = false;
        if (kind == TableKind::Transcript) {
            rendered = render_transcript_table(rows, shape, style);
        } else if (kind == TableKind::KeyValue) {
            rendered = render_key_value_table(rows, style);
        } else if (kind == TableKind::Matrix) {
            rendered = render_matrix_table(rows, shape, style);
        }
        if (!rendered) {
            rendered = render_data_table(rows, shape, style);
        }
        if (!rendered) {
            render_children(node, style);
            ensure_blank_line();
            return;
        }
        line_start_ = true;
        ensure_blank_line();
    }

    void render_node(const HtmlDoc::Node &node, const ComputedStyle &parent_style) {
        if (!node.valid()) {
            return;
        }
        if (node.is_text()) {
            write_text(node.text_view(), parent_style);
            return;
        }
        if (!node.is_element()) {
            return;
        }
        const std::string_view tag = node.tag_view();
        const ComputedStyle style = resolver_.compute(node, parent_style);
        if (style.display == Display::None) {
            return;
        }
        if (style.visibility == Visibility::Hidden) {
            // visibility is inherited, but a descendant may set
            // `visibility: visible` and become visible again. Skip this
            // element's own rendering and let the style cascade decide for
            // each child.
            render_children(node, style);
            return;
        }
        if (is_layout_container(node, style, false)) {
            render_layout_container(node, style);
            return;
        }
        if (!plain_ && options_.gfm && !in_footnote_ && is_footnote_container(node)) {
            if (const auto id = node.attr("id"); id.has_value() && !id->empty()) {
                const std::string key = doc_archive_path_ + "#" + *id;
                if (footnotes_.referenced.count(key) != 0) {
                    store_footnote(node, style, key);
                    return;
                }
            }
        }

        if (!plain_ && style.vertical_align != VerticalAlign::Baseline) {
            const std::string name = style.vertical_align == VerticalAlign::Super ? "sup" : "sub";
            out_ += "<";
            out_ += name;
            out_ += ">";
            ++raw_html_depth_;
            render_children(node, style);
            close_inline();
            --raw_html_depth_;
            out_ += "</";
            out_ += name;
            out_ += ">";
            line_start_ = false;
            return;
        }

        if (tag == "h1" || tag == "h2" || tag == "h3" || tag == "h4" || tag == "h5" || tag == "h6") {
            render_heading(node, style);
        } else if (tag == "p" || tag == "div" || tag == "section" || tag == "article" || tag == "aside" ||
                   tag == "header" || tag == "footer" || tag == "nav" || tag == "main" || tag == "address" ||
                   tag == "center" || tag == "form" || tag == "fieldset" || tag == "legend" || tag == "figure" ||
                   tag == "figcaption" || tag == "dt" || tag == "dd") {
            render_block(node, style);
        } else if (tag == "dl") {
            if (plain_ || !options_.gfm) {
                render_block(node, style);
            } else {
                render_definition_list(node, style);
            }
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
            render_code(node, style);
        } else if (tag == "a") {
            render_link(node, style);
        } else if (tag == "img") {
            render_image(node, style);
        } else if (tag == "br") {
            out_ += plain_ ? "\n" : "  \n";
            line_start_ = true;
        } else if (tag == "hr") {
            ensure_blank_line();
            out_ += plain_ ? "---" : "* * *";
            ensure_blank_line();
        } else if (tag == "table") {
            render_table(node, style);
        } else if (tag == "mark" || tag == "ins" || tag == "u" || tag == "ruby" || tag == "rt") {
            if (plain_) {
                render_children(node, style);
            } else {
                out_ += "<";
                out_ += tag;
                out_ += ">";
                ++raw_html_depth_;
                render_children(node, style);
                close_inline();
                --raw_html_depth_;
                out_ += "</";
                out_ += tag;
                out_ += ">";
                line_start_ = false;
            }
        } else if (tag == "rp") {
            if (plain_) {
                render_children(node, style);
            }
        } else if (tag == "q") {
            out_.push_back('"');
            render_children(node, style);
            out_.push_back('"');
        } else if (tag == "math") {
            if (plain_) {
                render_children(node, style);
            } else {
                std::string raw;
                serialize_raw_html(node, raw);
                out_ += raw;
                line_start_ = false;
            }
        } else if (tag == "svg") {
            if (!plain_ && has_visible_text(node)) {
                std::string raw;
                serialize_raw_html(node, raw);
                out_ += raw;
                line_start_ = false;
            }
        } else if (tag == "script" || tag == "style" || tag == "head" || tag == "title" || tag == "meta" ||
                   tag == "link" || tag == "base" || tag == "template" || tag == "noscript") {
            return;
        } else {
            render_children(node, style);
        }
    }
};

void append_footnote_definitions(std::string &out, const FootnoteState &footnotes) {
    std::vector<std::pair<std::size_t, const std::string *>> definitions;
    definitions.reserve(footnotes.numbers.size());
    for (const auto &[key, number] : footnotes.numbers) {
        const auto content = footnotes.contents.find(key);
        if (content != footnotes.contents.end()) {
            definitions.emplace_back(number, &content->second);
        }
    }
    if (definitions.empty()) {
        return;
    }
    std::sort(definitions.begin(), definitions.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    while (!out.empty() && out.back() == '\n') {
        out.pop_back();
    }
    if (!out.empty()) {
        out += "\n\n";
    }
    for (const auto &[number, content_ptr] : definitions) {
        std::string content = *content_ptr;
        while (!content.empty() && content.front() == '\n') {
            content.erase(content.begin());
        }
        while (!content.empty() && content.back() == '\n') {
            content.pop_back();
        }
        out += "[^";
        out += std::to_string(number);
        out += "]:";
        if (!content.empty()) {
            out.push_back(' ');
        }
        bool first_line = true;
        std::size_t start = 0;
        while (start < content.size()) {
            auto end = content.find('\n', start);
            if (end == std::string::npos) {
                end = content.size();
            }
            const std::string line = content.substr(start, end - start);
            if (line.empty()) {
                out.push_back('\n');
            } else {
                if (!first_line) {
                    out += "    ";
                }
                out += line;
                out.push_back('\n');
                first_line = false;
            }
            if (end == content.size()) {
                break;
            }
            start = end + 1;
        }
        if (content.empty()) {
            out.push_back('\n');
        }
        out.push_back('\n');
    }
}

struct ImportRule {
    std::string href;
    std::string media;
};

std::size_t skip_css_trivia(std::string_view css, std::size_t pos) {
    while (pos < css.size()) {
        if (std::isspace(static_cast<unsigned char>(css[pos])) != 0) {
            ++pos;
        } else if (pos + 1 < css.size() && css[pos] == '/' && css[pos + 1] == '*') {
            const auto end = css.find("*/", pos + 2);
            pos = end == std::string_view::npos ? css.size() : end + 2;
        } else {
            break;
        }
    }
    return pos;
}

bool may_have_import(std::string_view css) {
    for (std::size_t i = 0; i + 6 < css.size(); ++i) {
        if (css[i] != '@') {
            continue;
        }
        const auto matches = [&css, i](std::size_t offset, std::string_view word) {
            for (std::size_t j = 0; j < word.size(); ++j) {
                const auto c = static_cast<unsigned char>(css[i + offset + j]);
                if (std::tolower(c) != word[j]) {
                    return false;
                }
            }
            return true;
        };
        if (matches(1, "import")) {
            return true;
        }
    }
    return false;
}

std::vector<ImportRule> parse_imports(std::string_view css) {
    std::vector<ImportRule> imports;
    if (!may_have_import(css)) {
        return imports;
    }
    std::size_t pos = 0;
    while (true) {
        pos = skip_css_trivia(css, pos);
        if (pos >= css.size()) {
            break;
        }
        if (ascii_equal_ci(css.substr(pos, 8), "@charset")) {
            const auto end = css.find(';', pos);
            pos = end == std::string_view::npos ? css.size() : end + 1;
            continue;
        }
        if (!ascii_equal_ci(css.substr(pos, 7), "@import")) {
            break;
        }
        if (pos + 7 < css.size() && (std::isalnum(static_cast<unsigned char>(css[pos + 7])) != 0 ||
                                     css[pos + 7] == '-' || css[pos + 7] == '_')) {
            break;
        }

        std::size_t end = pos + 7;
        int depth = 0;
        char quote = '\0';
        while (end < css.size()) {
            const char c = css[end];
            if (quote != '\0') {
                if (c == '\\' && end + 1 < css.size()) {
                    ++end;
                } else if (c == quote) {
                    quote = '\0';
                }
            } else if (c == '\'' || c == '"') {
                quote = c;
            } else if (c == '(') {
                ++depth;
            } else if (c == ')' && depth > 0) {
                --depth;
            } else if (c == ';' && depth == 0) {
                break;
            }
            ++end;
        }
        std::string body = trim(std::string(css.substr(pos + 7, end - (pos + 7))));

        std::size_t cursor = 0;
        std::string href;
        if (cursor < body.size() && (body[cursor] == '\'' || body[cursor] == '"')) {
            const char delimiter = body[cursor++];
            while (cursor < body.size() && body[cursor] != delimiter) {
                if (body[cursor] == '\\' && cursor + 1 < body.size()) {
                    ++cursor;
                }
                href.push_back(body[cursor++]);
            }
            if (cursor < body.size()) {
                ++cursor;
            }
        } else if (ascii_equal_ci(body.substr(cursor, 4), "url(")) {
            cursor += 4;
            while (cursor < body.size() && std::isspace(static_cast<unsigned char>(body[cursor])) != 0) {
                ++cursor;
            }
            if (cursor < body.size() && (body[cursor] == '\'' || body[cursor] == '"')) {
                const char delimiter = body[cursor++];
                while (cursor < body.size() && body[cursor] != delimiter) {
                    if (body[cursor] == '\\' && cursor + 1 < body.size()) {
                        ++cursor;
                    }
                    href.push_back(body[cursor++]);
                }
                if (cursor < body.size()) {
                    ++cursor;
                }
                while (cursor < body.size() && std::isspace(static_cast<unsigned char>(body[cursor])) != 0) {
                    ++cursor;
                }
            } else {
                while (cursor < body.size() && body[cursor] != ')') {
                    href.push_back(body[cursor++]);
                }
                href = trim(std::move(href));
            }
            if (cursor < body.size() && body[cursor] == ')') {
                ++cursor;
            }
        } else {
            while (cursor < body.size() && std::isspace(static_cast<unsigned char>(body[cursor])) == 0) {
                href.push_back(body[cursor++]);
            }
        }

        if (!href.empty()) {
            imports.push_back(ImportRule{std::move(href), trim(body.substr(cursor))});
        }
        pos = end < css.size() ? end + 1 : css.size();
    }
    return imports;
}

void add_stylesheet_with_imports(const Book &book, const std::string &base_href, std::string_view css,
                                 const std::string &source_name, StyleResolver &resolver, const Log &log,
                                 std::set<std::string> &seen, int depth) {
    if (depth > 8) {
        return;
    }
    for (const auto &import : parse_imports(css)) {
        if (!import.media.empty() && !media_query_allows(import.media)) {
            continue;
        }
        const std::string resolved = resolve_href(base_href, import.href);
        std::string fragment;
        const std::string clean = strip_fragment(resolved, fragment);
        if (!seen.insert(clean).second) {
            continue;
        }
        const auto *item = book.manifest_by_href(clean);
        if (item == nullptr || !is_css_media_type(item->media_type)) {
            log.debug("Missing imported stylesheet: " + clean);
            continue;
        }
        add_stylesheet_with_imports(book, item->href, item->text(), item->href, resolver, log, seen, depth + 1);
    }
    try {
        resolver.add_stylesheet(css, source_name);
    } catch (const std::exception &error) {
        log.warn(std::string("Cannot parse stylesheet ") + source_name + ": " + error.what());
    }
}

// Most <style> elements contain exactly one text node. Return a view into the
// DOM in that case; fall back to the concatenating text_content() only for
// split or unusual content.
std::string_view style_text_view(const HtmlDoc::Node &node, std::string &fallback) {
    const auto child = node.first_child();
    if (child.valid() && child.is_text() && !child.next_sibling().valid()) {
        return child.text_view();
    }
    fallback = node.text_content();
    return fallback;
}

void add_document_styles_in_order(const Book &book, const HtmlDoc::Node &node, const std::string &doc_href,
                                  StyleResolver &resolver, const Log &log, std::set<std::string> &seen) {
    if (!node.valid()) {
        return;
    }
    if (node.is_element()) {
        const std::string_view tag = node.tag_view();
        if (tag == "link") {
            const auto rel = node.attr("rel");
            const auto href = node.attr("href");
            if (rel.has_value() && href.has_value() && ascii_contains_ci(*rel, "stylesheet")) {
                const std::string resolved = resolve_href(doc_href, *href);
                std::string fragment;
                const std::string clean = strip_fragment(resolved, fragment);
                const auto media = node.attr("media");
                if (media.has_value() && !media_query_allows(*media)) {
                    // A print-only link must not consume the href: a later
                    // screen link may still apply.
                } else if (seen.insert(clean).second) {
                    const auto *item = book.manifest_by_href(clean);
                    if (item == nullptr || !is_css_media_type(item->media_type)) {
                        log.debug("Missing stylesheet: " + clean);
                    } else {
                        add_stylesheet_with_imports(book, item->href, item->text(), item->href, resolver, log, seen, 0);
                    }
                }
            }
        } else if (tag == "style") {
            const auto media = node.attr("media");
            if (!media.has_value() || media_query_allows(*media)) {
                std::string fallback;
                add_stylesheet_with_imports(book, doc_href, style_text_view(node, fallback), doc_href + "#style",
                                            resolver, log, seen, 0);
            }
        }
    }
    for (auto child = node.first_child(); child.valid(); child = child.next_sibling()) {
        add_document_styles_in_order(book, child, doc_href, resolver, log, seen);
    }
}

void add_document_styles(const Book &book, const HtmlDoc &document, const std::string &doc_href,
                         StyleResolver &resolver, const Log &log, const MarkdownOptions &options) {
    std::set<std::string> seen;
    add_document_styles_in_order(book, document.document_node(), doc_href, resolver, log, seen);

    if (!options.extra_css.empty()) {
        try {
            resolver.add_stylesheet(options.extra_css, "extra.css");
        } catch (const std::exception &error) {
            log.warn(std::string("Cannot parse extra CSS: ") + error.what());
        }
    }
}

// 128-bit content fingerprint for the effective stylesheet sequence. It is
// compared only to decide whether parsed CSS can be reused, so two independent
// hashes keep collisions negligible while avoiding a full CSS copy per
// document.
struct StyleSignature {
    std::uint64_t first = 1469598103934665603ull;
    std::uint64_t second = 1099511628211ull;

    void add_byte(unsigned char value) {
        first = (first ^ value) * 1099511628211ull;
        second = (second ^ value) * 14029467366897019727ull;
    }

    void add_u64(std::uint64_t value) {
        for (int i = 0; i < 8; ++i) {
            add_byte(static_cast<unsigned char>((value >> (i * 8)) & 0xffu));
        }
    }

    void add(std::string_view text) {
        add_u64(text.size());
        for (const unsigned char c : text) {
            add_byte(c);
        }
    }

    void add(char kind, std::string_view text) {
        add_byte(static_cast<unsigned char>(kind));
        add(text);
    }

    [[nodiscard]] bool operator==(const StyleSignature &other) const {
        return first == other.first && second == other.second;
    }
    [[nodiscard]] bool operator!=(const StyleSignature &other) const {
        return !(*this == other);
    }
};

void append_style_signature(const HtmlDoc::Node &node, const std::string &doc_href, std::set<std::string> &seen,
                            StyleSignature &signature) {
    if (!node.valid()) {
        return;
    }
    if (node.is_element()) {
        const std::string_view tag = node.tag_view();
        if (tag == "link") {
            const auto rel = node.attr("rel");
            const auto href = node.attr("href");
            if (rel.has_value() && href.has_value() && ascii_contains_ci(*rel, "stylesheet")) {
                const std::string resolved = resolve_href(doc_href, *href);
                std::string fragment;
                const std::string clean = strip_fragment(resolved, fragment);
                const auto media = node.attr("media");
                if (media.has_value() && !media_query_allows(*media)) {
                    // Print-only link: not part of the effective cascade.
                } else if (seen.insert(clean).second) {
                    signature.add('L', clean);
                }
            }
        } else if (tag == "style") {
            const auto media = node.attr("media");
            if (!media.has_value() || media_query_allows(*media)) {
                // Inline CSS may contain @import rules, which resolve against
                // the document href. Keep the document in the signature.
                signature.add('S', doc_href);
                std::string fallback;
                signature.add(style_text_view(node, fallback));
            }
        }
    }
    for (auto child = node.first_child(); child.valid(); child = child.next_sibling()) {
        append_style_signature(child, doc_href, seen, signature);
    }
}

StyleSignature document_style_signature(const HtmlDoc &document, const std::string &doc_href,
                                        const MarkdownOptions &options) {
    StyleSignature signature;
    std::set<std::string> seen;
    append_style_signature(document.document_node(), doc_href, seen, signature);
    if (!options.extra_css.empty()) {
        signature.add('X', options.extra_css);
    }
    return signature;
}

bool contains_ci(std::string_view haystack, std::string_view needle) {
    if (needle.empty() || needle.size() > haystack.size()) {
        return false;
    }
    const auto lower = [](char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); };
    for (std::size_t i = 0; i + needle.size() <= haystack.size(); ++i) {
        std::size_t j = 0;
        while (j < needle.size() && lower(haystack[i + j]) == lower(needle[j])) {
            ++j;
        }
        if (j == needle.size()) {
            return true;
        }
    }
    return false;
}

bool book_may_have_footnotes(const Book &book) {
    for (const auto &spine : book.spine) {
        if (spine.manifest_index >= book.manifest.size()) {
            continue;
        }
        const auto &item = book.manifest[spine.manifest_index];
        if (!is_html_media_type(item.media_type)) {
            continue;
        }
        const std::string &text = item.text();
        if (contains_ci(text, "noteref") || contains_ci(text, "doc-footnote") || contains_ci(text, "doc-endnote") ||
            contains_ci(text, "epub:type=\"footnote\"") || contains_ci(text, "epub:type='footnote'") ||
            contains_ci(text, "epub:type=\"endnote\"") || contains_ci(text, "epub:type='endnote'")) {
            return true;
        }
    }
    return false;
}

void index_footnote_nodes(const HtmlDoc::Node &node, const std::string &doc_archive_path, FootnoteState &footnotes) {
    if (!node.valid()) {
        return;
    }
    if (node.is_element()) {
        if (const auto id = node.attr("id"); id.has_value() && !id->empty() && is_footnote_container(node)) {
            footnotes.targets.insert(doc_archive_path + "#" + *id);
        }
        if (is_noteref(node)) {
            if (const auto href = node.attr("href"); href.has_value()) {
                if (const auto key = footnote_key(*href, doc_archive_path); key.has_value()) {
                    footnotes.referenced.insert(*key);
                }
            }
        }
    }
    for (auto child = node.first_child(); child.valid(); child = child.next_sibling()) {
        index_footnote_nodes(child, doc_archive_path, footnotes);
    }
}

void index_footnotes(const Book &book, FootnoteState &footnotes, const Log &log) {
    if (!book_may_have_footnotes(book)) {
        return;
    }
    for (const auto &spine : book.spine) {
        if (spine.manifest_index >= book.manifest.size()) {
            continue;
        }
        const auto &item = book.manifest[spine.manifest_index];
        if (!is_html_media_type(item.media_type)) {
            continue;
        }
        HtmlDoc document;
        try {
            document.parse(item.text());
        } catch (const LimitError &) {
            throw;
        } catch (const std::exception &error) {
            log.debug(std::string("Cannot index footnotes in ") + item.href + ": " + error.what());
            continue;
        }
        index_footnote_nodes(document.document_node(), item.archive_path.empty() ? item.href : item.archive_path,
                             footnotes);
    }
}

std::size_t display_width(std::string_view text) {
    std::size_t width = 0;
    for (const unsigned char c : text) {
        if ((c & 0xC0) != 0x80) {
            ++width;
        }
    }
    return width;
}

bool is_list_marker(const std::string &line, std::size_t start, std::size_t &marker_end) {
    if (start >= line.size()) {
        return false;
    }
    const char c = line[start];
    if ((c == '-' || c == '*' || c == '+') && start + 1 < line.size() &&
        std::isspace(static_cast<unsigned char>(line[start + 1])) != 0) {
        marker_end = start + 1;
        return true;
    }
    std::size_t end = start;
    while (end < line.size() && std::isdigit(static_cast<unsigned char>(line[end])) != 0) {
        ++end;
    }
    if (end > start && end + 1 < line.size() && (line[end] == '.' || line[end] == ')') &&
        std::isspace(static_cast<unsigned char>(line[end + 1])) != 0) {
        marker_end = end + 1;
        return true;
    }
    return false;
}

std::string wrap_text(const std::string &text, std::size_t width, bool force, bool markdown) {
    if (width == 0) {
        return text;
    }
    std::string out;
    out.reserve(text.size() + text.size() / 20);
    bool in_fence = false;
    char fence_char = '\0';
    std::size_t fence_length = 0;

    std::size_t start = 0;
    while (start < text.size()) {
        auto end = text.find('\n', start);
        if (end == std::string::npos) {
            end = text.size();
        }
        std::string line = text.substr(start, end - start);

        if (markdown) {
            std::size_t run = 0;
            while (run < line.size() && (line[run] == '`' || line[run] == '~')) {
                ++run;
            }
            if (run >= 3 && (line[0] == '`' || line[0] == '~') && (run == line.size() || line[run] == ' ')) {
                if (!in_fence) {
                    in_fence = true;
                    fence_char = line[0];
                    fence_length = run;
                } else if (line[0] == fence_char && run >= fence_length) {
                    in_fence = false;
                }
                out += line;
                out.push_back('\n');
                if (end == text.size()) {
                    break;
                }
                start = end + 1;
                continue;
            }
            if (in_fence || line.empty() || line[0] == '#' || line[0] == '|' || line[0] == '<' ||
                line.rfind("[^", 0) == 0 || line == "---" || line.rfind("    ", 0) == 0 || line[0] == '\t') {
                out += line;
                out.push_back('\n');
                if (end == text.size()) {
                    break;
                }
                start = end + 1;
                continue;
            }
            // A Markdown hard break is significant line structure; wrapping
            // the preceding line would change what the reader sees.
            if (line.size() >= 2 && line[line.size() - 1] == ' ' && line[line.size() - 2] == ' ') {
                out += line;
                out.push_back('\n');
                if (end == text.size()) {
                    break;
                }
                start = end + 1;
                continue;
            }
        }

        std::size_t content_start = 0;
        std::string quote_prefix;
        while (markdown && content_start < line.size() && line[content_start] == '>') {
            quote_prefix += "> ";
            ++content_start;
            if (content_start < line.size() && line[content_start] == ' ') {
                ++content_start;
            }
        }
        std::size_t indent_end = content_start;
        while (indent_end < line.size() && (line[indent_end] == ' ' || line[indent_end] == '\t')) {
            ++indent_end;
        }

        std::string first_prefix = line.substr(0, indent_end);
        std::string continuation = first_prefix;
        std::size_t marker_end = 0;
        if (markdown && is_list_marker(line, indent_end, marker_end)) {
            while (marker_end < line.size() && std::isspace(static_cast<unsigned char>(line[marker_end])) != 0) {
                ++marker_end;
            }
            first_prefix = line.substr(0, marker_end);
            continuation = quote_prefix + std::string(first_prefix.size() - quote_prefix.size(), ' ');
            content_start = marker_end;
        } else {
            content_start = indent_end;
        }

        if (display_width(line) <= width) {
            out += line;
            out.push_back('\n');
            if (end == text.size()) {
                break;
            }
            start = end + 1;
            continue;
        }

        const std::string content = line.substr(content_start);
        const std::size_t prefix_width = display_width(first_prefix);
        const std::size_t continuation_width = display_width(continuation);
        std::size_t position = 0;
        std::string current = first_prefix;
        std::size_t current_width = prefix_width;
        bool wrote_any = false;

        auto flush = [&]() {
            out += current;
            out.push_back('\n');
            current = continuation;
            current_width = continuation_width;
            wrote_any = false;
        };

        while (position < content.size()) {
            while (position < content.size() && std::isspace(static_cast<unsigned char>(content[position])) != 0) {
                ++position;
            }
            if (position >= content.size()) {
                break;
            }
            std::size_t word_end = content.find(' ', position);
            if (word_end == std::string::npos) {
                word_end = content.size();
            }
            std::string word = content.substr(position, word_end - position);
            position = word_end;
            std::size_t word_width = display_width(word);

            if (wrote_any && current_width + 1 + word_width > width) {
                flush();
            }
            if (!wrote_any) {
                if (current_width + word_width > width && force && word_width > 1) {
                    std::string remaining = word;
                    while (!remaining.empty()) {
                        const std::size_t available = width > current_width ? width - current_width : 1;
                        std::size_t take = 0;
                        std::size_t taken_width = 0;
                        while (take < remaining.size() && taken_width < available) {
                            if ((static_cast<unsigned char>(remaining[take]) & 0xC0) != 0x80) {
                                ++taken_width;
                            }
                            ++take;
                        }
                        if (take == 0) {
                            take = 1;
                        }
                        current += remaining.substr(0, take);
                        current_width += taken_width;
                        remaining.erase(0, take);
                        if (!remaining.empty()) {
                            flush();
                        }
                    }
                    wrote_any = true;
                    continue;
                }
                current += word;
                current_width += word_width;
                wrote_any = true;
            } else {
                current.push_back(' ');
                current += word;
                current_width += 1 + word_width;
            }
        }
        if (!line.empty() && line.size() >= 2 && line[line.size() - 1] == ' ' && line[line.size() - 2] == ' ') {
            current += "  ";
        }
        out += current;
        out.push_back('\n');

        if (end == text.size()) {
            break;
        }
        start = end + 1;
    }
    return out;
}

std::string build_toc(const Book &book, bool plain, bool gfm);

const char *display_name(Display display) {
    switch (display) {
    case Display::Inline:
        return "inline";
    case Display::Block:
        return "block";
    case Display::None:
        return "none";
    }
    return "inline";
}

const char *white_space_name(WhiteSpace value) {
    switch (value) {
    case WhiteSpace::Normal:
        return "normal";
    case WhiteSpace::Pre:
        return "pre";
    case WhiteSpace::PreWrap:
        return "pre-wrap";
    case WhiteSpace::PreLine:
        return "pre-line";
    case WhiteSpace::BreakSpaces:
        return "break-spaces";
    case WhiteSpace::Nowrap:
        return "nowrap";
    }
    return "normal";
}

const char *text_transform_name(TextTransform value) {
    switch (value) {
    case TextTransform::None:
        return "none";
    case TextTransform::Uppercase:
        return "uppercase";
    case TextTransform::Lowercase:
        return "lowercase";
    case TextTransform::Capitalize:
        return "capitalize";
    }
    return "none";
}

const char *list_style_name(ListStyle value) {
    switch (value) {
    case ListStyle::Disc:
        return "disc";
    case ListStyle::Circle:
        return "circle";
    case ListStyle::Square:
        return "square";
    case ListStyle::None:
        return "none";
    case ListStyle::Decimal:
        return "decimal";
    case ListStyle::Other:
        return "other";
    }
    return "disc";
}

const char *vertical_align_name(VerticalAlign value) {
    switch (value) {
    case VerticalAlign::Baseline:
        return "baseline";
    case VerticalAlign::Super:
        return "super";
    case VerticalAlign::Sub:
        return "sub";
    }
    return "baseline";
}

std::string style_dump_text(std::string text) {
    text = collapse_ws(text);
    if (text.size() > 60) {
        text.resize(60);
    }
    for (auto &c : text) {
        if (c == '\t' || c == '\n' || c == '\r') {
            c = ' ';
        }
    }
    return text;
}

void dump_style_nodes(const HtmlDoc::Node &node, const ComputedStyle &parent, const StyleResolver &resolver,
                      const std::string &document, std::ostream &out) {
    if (!node.valid()) {
        return;
    }
    if (!node.is_element()) {
        for (auto child = node.first_child(); child.valid(); child = child.next_sibling()) {
            dump_style_nodes(child, parent, resolver, document, out);
        }
        return;
    }
    const auto style = resolver.compute(node, parent);
    out << style_dump_text(document) << '\t' << node.tag() << '\t' << style_dump_text(node.attr("id").value_or(""))
        << '\t' << style_dump_text(node.attr("class").value_or("")) << '\t' << display_name(style.display) << '\t'
        << (style.visibility == Visibility::Hidden ? "hidden" : "visible") << '\t' << style.font_weight << '\t'
        << (style.italic() ? "italic" : "normal") << '\t' << style.font_size_px << '\t'
        << white_space_name(style.white_space) << '\t' << text_transform_name(style.text_transform) << '\t'
        << list_style_name(style.list_style) << '\t' << (style.line_through ? "line-through" : "none") << '\t'
        << vertical_align_name(style.vertical_align) << '\t' << style_dump_text(node.text_content()) << '\n';
    for (auto child = node.first_child(); child.valid(); child = child.next_sibling()) {
        dump_style_nodes(child, style, resolver, document, out);
    }
}

void dump_styles(const HtmlDoc &document, const StyleResolver &resolver, const std::string &doc_href,
                 std::ostream &out) {
    auto body = document.body();
    if (!body.valid()) {
        body = document.document_node();
    }
    if (!body.valid()) {
        return;
    }
    ComputedStyle root_style = resolver.root_style();
    const auto html = document.document_node().find_first("html");
    if (html.valid()) {
        root_style = resolver.compute(html, root_style);
    }
    dump_style_nodes(body, root_style, resolver, doc_href, out);
}

RenderedText render_common(const Book &book, const MarkdownOptions &options, const Log &log, bool plain) {
    ImageMap images = build_image_map(book);
    FootnoteState footnotes;
    if (!plain && options.gfm) {
        index_footnotes(book, footnotes, log);
    }
    std::ofstream style_dump;
    if (!options.debug_styles_path.empty()) {
        const std::filesystem::path path(options.debug_styles_path);
        std::error_code ignored;
        if (!path.parent_path().empty()) {
            std::filesystem::create_directories(path.parent_path(), ignored);
        }
        style_dump.open(path, std::ios::binary | std::ios::trunc);
        if (!style_dump) {
            log.warn("Cannot write style dump: " + options.debug_styles_path);
        } else {
            style_dump << "document\ttag\tid\tclass\tdisplay\tvisibility\tfont-weight\tfont-style\tfont-size\t"
                          "white-space\ttext-transform\tlist-style\ttext-decoration\tvertical-align\ttext\n";
        }
    }

    RenderedText result;
    std::size_t html_bytes = 0;
    for (const auto &spine : book.spine) {
        if (spine.manifest_index < book.manifest.size() &&
            is_html_media_type(book.manifest[spine.manifest_index].media_type)) {
            html_bytes += book.manifest[spine.manifest_index].data.size();
        }
    }
    result.text.reserve(html_bytes / 2 + 4096);
    std::set<std::string> used = images.used;
    layout::FurnitureState layout_state;
    std::unique_ptr<StyleResolver> resolver;
    StyleSignature style_signature;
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
            document.parse(item.text());
        } catch (const LimitError &) {
            throw;
        } catch (const std::exception &error) {
            log.warn(std::string("Cannot parse ") + item.href + ": " + error.what());
            continue;
        }
        const StyleSignature signature = document_style_signature(document, item.href, options);
        const bool reuse_styles = resolver != nullptr && signature == style_signature;
        if (!reuse_styles) {
            resolver = std::make_unique<StyleResolver>(options.base_font_size_px);
            if (!options.filter_css.empty()) {
                resolver->set_ignored_properties(
                    std::unordered_set<std::string>(options.filter_css.begin(), options.filter_css.end()));
            }
            add_document_styles(book, document, item.href, *resolver, log, options);
            style_signature = signature;
            resolver->prepare(document);
        } else {
            resolver->prepare_reusing(document);
        }
        if (style_dump) {
            dump_styles(document, *resolver, item.href, style_dump);
        }

        Writer writer(book, options, log, images, *resolver, footnotes, layout_state, plain);
        writer.render_document(document, item.href, item.archive_path);
        result.text += writer.take();
    }
    append_footnote_definitions(result.text, footnotes);
    used.insert(images.used.begin(), images.used.end());
    const std::string cover = book.cover_href();
    if (!cover.empty() && images.by_href.find(cover) != images.by_href.end()) {
        used.insert(cover);
    }
    result.used_images.assign(used.begin(), used.end());
    if (options.inline_toc) {
        const std::string toc = build_toc(book, plain, options.gfm);
        if (!toc.empty()) {
            result.text = toc + result.text;
        }
    }
    if (options.max_line_length > 0) {
        result.text = wrap_text(result.text, static_cast<std::size_t>(options.max_line_length),
                                options.force_max_line_length, !plain);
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
        if (item->data.empty() && item->compressed_data.empty()) {
            continue;
        }
        OutputImage image;
        image.href = item->href;
        image.name = prefix + "/" + name;
        image.item = item;
        result.push_back(std::move(image));
    }
    return result;
}

} // namespace ce
