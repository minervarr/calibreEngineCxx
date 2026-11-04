#include "ce/css.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <lexbor/css/css.h>
#include <lexbor/dom/interface.h>
#include <lexbor/dom/interfaces/element.h>
#include <lexbor/selectors/selectors.h>

#include "ce/error.hpp"
#include "ce/xml.hpp"

namespace ce {

namespace {

enum class ValueKind : unsigned char { Keyword, Length, Percentage, Number, Auto };

// Known properties are classified once while parsing a declaration. Unknown
// properties are still stored in full; this is only a dispatch shortcut, not
// a filter.
enum class Property : unsigned char {
    Unknown,
    Display,
    Visibility,
    FontStyle,
    FontWeight,
    FontSize,
    FontFamily,
    Margin,
    MarginTop,
    MarginBottom,
    Font,
    WhiteSpace,
    TextTransform,
    ListStyle,
    ListStyleType,
    LineHeight,
    TextAlign,
    TextIndent,
    Position,
    Left,
    Right,
    Top,
    Bottom,
    Width,
    Height,
    TextDecoration,
    TextDecorationLine,
    VerticalAlign
};

struct PropertyName {
    std::string_view name;
    Property property;
};

constexpr PropertyName kPropertyNames[] = {
    {"display", Property::Display},
    {"visibility", Property::Visibility},
    {"font-style", Property::FontStyle},
    {"font-weight", Property::FontWeight},
    {"font-size", Property::FontSize},
    {"font-family", Property::FontFamily},
    {"margin", Property::Margin},
    {"margin-top", Property::MarginTop},
    {"margin-bottom", Property::MarginBottom},
    {"font", Property::Font},
    {"white-space", Property::WhiteSpace},
    {"text-transform", Property::TextTransform},
    {"list-style", Property::ListStyle},
    {"list-style-type", Property::ListStyleType},
    {"line-height", Property::LineHeight},
    {"text-align", Property::TextAlign},
    {"text-indent", Property::TextIndent},
    {"position", Property::Position},
    {"left", Property::Left},
    {"right", Property::Right},
    {"top", Property::Top},
    {"bottom", Property::Bottom},
    {"width", Property::Width},
    {"height", Property::Height},
    {"text-decoration", Property::TextDecoration},
    {"text-decoration-line", Property::TextDecorationLine},
    {"vertical-align", Property::VerticalAlign},
};

constexpr Property classify_property(std::string_view name) {
    for (const auto &entry : kPropertyNames) {
        if (entry.name == name) {
            return entry.property;
        }
    }
    return Property::Unknown;
}

struct StyleValue {
    ValueKind kind = ValueKind::Keyword;
    std::string keyword;
    double number = 0.0;
    LengthUnit unit = LengthUnit::Px;
};

struct StyleDecl {
    std::string name;
    Property property = Property::Unknown;
    StyleValue value;
    std::string raw_value;
    bool important = false;
    bool has_var = false;
};

// One declaration taking part in the cascade. Keeping this per declaration
// (rather than per rule) lets `!important` compete with inline styles and
// with declarations from other rules.
struct MatchedDecl {
    bool important = false;
    int origin = 1; // 0 = UA, 1 = author, 2 = inline
    std::uint32_t specificity = 0;
    std::size_t order = 0;
    const StyleDecl *declaration = nullptr;
};

bool matched_before(const MatchedDecl &a, const MatchedDecl &b) {
    if (a.important != b.important) {
        return !a.important;
    }
    if (a.origin != b.origin) {
        return a.origin < b.origin;
    }
    if (a.specificity != b.specificity) {
        return a.specificity < b.specificity;
    }
    return a.order < b.order;
}

// Most elements match a handful of declarations. libstdc++'s stable_sort
// allocates a temporary buffer even for tiny ranges, so use a stable insertion
// sort below a threshold and keep stable_sort for adversarial rule counts.
void sort_matched(std::vector<MatchedDecl> &values) {
    if (values.size() > 64) {
        std::stable_sort(values.begin(), values.end(), matched_before);
        return;
    }
    for (std::size_t i = 1; i < values.size(); ++i) {
        MatchedDecl value = values[i];
        std::size_t j = i;
        while (j > 0 && matched_before(value, values[j - 1])) {
            values[j] = values[j - 1];
            --j;
        }
        values[j] = value;
    }
}

std::string lower_ascii(std::string text);

struct StyleState {
    ComputedStyle style;
    const ComputedStyle *parent = nullptr;
    ComputedStyle ua_style;
    std::optional<StyleValue> font_size;
    std::optional<StyleValue> margin_top;
    std::optional<StyleValue> margin_bottom;
};

enum class WideKeyword : unsigned char { None, Inherit, Initial, Unset, Revert };

WideKeyword wide_keyword(const StyleValue &value) {
    if (value.kind != ValueKind::Keyword) {
        return WideKeyword::None;
    }
    if (value.keyword == "inherit") {
        return WideKeyword::Inherit;
    }
    if (value.keyword == "initial") {
        return WideKeyword::Initial;
    }
    if (value.keyword == "unset") {
        return WideKeyword::Unset;
    }
    if (value.keyword == "revert" || value.keyword == "revert-layer") {
        return WideKeyword::Revert;
    }
    return WideKeyword::None;
}

bool inherited_property(Property property) {
    switch (property) {
    case Property::Visibility:
    case Property::Font:
    case Property::FontStyle:
    case Property::FontWeight:
    case Property::FontSize:
    case Property::FontFamily:
    case Property::WhiteSpace:
    case Property::TextTransform:
    case Property::ListStyle:
    case Property::ListStyleType:
    case Property::LineHeight:
    case Property::TextAlign:
    case Property::TextIndent:
        return true;
    default:
        return false;
    }
}

bool is_custom_property(const std::string &name) {
    return name.size() > 2 && name[0] == '-' && name[1] == '-';
}

bool contains_var(std::string_view value) {
    for (std::size_t i = 0; i + 3 < value.size(); ++i) {
        if ((value[i] == 'v' || value[i] == 'V') && (value[i + 1] == 'a' || value[i + 1] == 'A') &&
            (value[i + 2] == 'r' || value[i + 2] == 'R') && value[i + 3] == '(') {
            return true;
        }
    }
    return false;
}

std::optional<std::string> resolve_vars(std::string_view value, const CustomProperties *properties, int depth);

lxb_status_t append_string(const lxb_char_t *data, std::size_t length, void *ctx) {
    auto *out = static_cast<std::string *>(ctx);
    out->append(reinterpret_cast<const char *>(data), length);
    return LXB_STATUS_OK;
}

std::string serialize_declaration(const lxb_css_rule_declaration_t *declaration) {
    std::string out;
    lxb_css_rule_declaration_serialize(declaration, append_string, &out);
    return out;
}

std::string lower_ascii(std::string text) {
    for (auto &c : text) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return text;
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

std::size_t rfind_important(std::string_view text) {
    if (text.size() < 10) {
        return std::string_view::npos;
    }
    for (std::size_t i = text.size(); i >= 10; --i) {
        const std::size_t pos = i - 10;
        if (text[pos] == '!' && ascii_equal_ci(text.substr(pos + 1, 9), "important")) {
            return pos;
        }
    }
    return std::string_view::npos;
}

bool starts_with_number(std::string_view text) {
    if (text.empty()) {
        return false;
    }
    std::size_t i = 0;
    if ((text[i] == '+' || text[i] == '-') && i + 1 < text.size()) {
        ++i;
    }
    return i < text.size() && (std::isdigit(static_cast<unsigned char>(text[i])) != 0 || text[i] == '.');
}

StyleValue parse_value_text(std::string text) {
    text = trim(std::move(text));
    std::string lower_storage = lower_ascii(text);
    const std::string_view lower = lower_storage;

    if (lower == "auto") {
        return StyleValue{ValueKind::Auto, {}, 0.0, LengthUnit::Px};
    }
    if (lower == "none" || lower == "normal" || lower == "bold" || lower == "bolder" || lower == "lighter" ||
        lower == "italic" || lower == "oblique" || lower == "hidden" || lower == "collapse" || lower == "visible" ||
        lower == "pre" || lower == "pre-wrap" || lower == "pre-line" || lower == "break-spaces" || lower == "nowrap" ||
        lower == "block" || lower == "inline" || lower == "inline-block" || lower == "inline-table" ||
        lower == "inline-flex" || lower == "inline-grid" || lower == "table" || lower == "table-row" ||
        lower == "table-cell" || lower == "table-row-group" || lower == "table-header-group" ||
        lower == "table-footer-group" || lower == "table-column" || lower == "table-column-group" ||
        lower == "table-caption" || lower == "flex" || lower == "grid" || lower == "list-item" ||
        lower == "flow-root" || lower == "contents" || lower == "ruby" || lower == "ruby-base" ||
        lower == "ruby-text" || lower == "xx-small" || lower == "x-small" || lower == "small" || lower == "medium" ||
        lower == "large" || lower == "x-large" || lower == "xx-large" || lower == "xxx-large" || lower == "larger" ||
        lower == "smaller") {
        return StyleValue{ValueKind::Keyword, std::move(lower_storage), 0.0, LengthUnit::Px};
    }

    if (lower.size() > 1 && lower.back() == '%' && starts_with_number(lower)) {
        return StyleValue{ValueKind::Percentage, {}, std::strtod(lower_storage.c_str(), nullptr), LengthUnit::Percent};
    }
    if (starts_with_number(lower)) {
        char *end = nullptr;
        const double number = std::strtod(lower_storage.c_str(), &end);
        if (end != nullptr && *end != '\0') {
            const std::string_view unit(end);
            LengthUnit parsed_unit = LengthUnit::Other;
            if (unit == "px") {
                parsed_unit = LengthUnit::Px;
            } else if (unit == "pt") {
                parsed_unit = LengthUnit::Pt;
            } else if (unit == "pc") {
                parsed_unit = LengthUnit::Pc;
            } else if (unit == "in") {
                parsed_unit = LengthUnit::In;
            } else if (unit == "cm") {
                parsed_unit = LengthUnit::Cm;
            } else if (unit == "mm") {
                parsed_unit = LengthUnit::Mm;
            } else if (unit == "em") {
                parsed_unit = LengthUnit::Em;
            } else if (unit == "rem") {
                parsed_unit = LengthUnit::Rem;
            } else if (unit == "ex") {
                parsed_unit = LengthUnit::Ex;
            } else if (unit == "ch") {
                parsed_unit = LengthUnit::Ch;
            } else if (unit == "%") {
                return StyleValue{ValueKind::Percentage, {}, number, LengthUnit::Percent};
            }
            return StyleValue{ValueKind::Length, {}, number, parsed_unit};
        }
        return StyleValue{ValueKind::Number, {}, number, LengthUnit::Px};
    }

    return StyleValue{ValueKind::Keyword, std::move(lower_storage), 0.0, LengthUnit::Px};
}

std::optional<StyleDecl> parse_declaration(const lxb_css_rule_declaration_t *declaration) {
    if (declaration == nullptr) {
        return std::nullopt;
    }
    std::string text = serialize_declaration(declaration);
    const auto colon = text.find(':');
    if (colon == std::string::npos) {
        return std::nullopt;
    }
    std::string name = trim(text.substr(0, colon));
    // Property names are ASCII case-insensitive, except for custom
    // properties, whose names are case-sensitive.
    if (name.rfind("--", 0) != 0) {
        for (auto &c : name) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
    }
    std::string value_text = trim(text.substr(colon + 1));
    const auto important_pos = rfind_important(value_text);
    if (important_pos != std::string::npos) {
        value_text = trim(value_text.substr(0, important_pos));
    }
    if (name.empty() || value_text.empty()) {
        return std::nullopt;
    }
    StyleDecl result;
    result.name = std::move(name);
    result.property = classify_property(result.name);
    result.raw_value = value_text;
    result.has_var = contains_var(result.raw_value);
    result.value = parse_value_text(std::move(value_text));
    result.important = declaration->important;
    return result;
}

std::vector<StyleDecl> parse_declaration_list(lxb_css_rule_declaration_list_t *list) {
    std::vector<StyleDecl> result;
    if (list == nullptr) {
        return result;
    }
    for (lxb_css_rule_t *rule = list->first; rule != nullptr; rule = rule->next) {
        if (rule->type != LXB_CSS_RULE_DECLARATION) {
            continue;
        }
        if (auto declaration = parse_declaration(lxb_css_rule_declaration(rule))) {
            result.push_back(std::move(*declaration));
        }
    }
    return result;
}

void apply_style_value(StyleState &state, Property property, const StyleValue &value, const std::string &raw_value);

double length_to_px(const Length &length, double font_size_px, double root_font_size_px);

double length_to_px(const Length &length, double font_size_px, double root_font_size_px) {
    if (length.kind == LengthKind::Auto || length.kind == LengthKind::Percentage) {
        return 0.0;
    }
    if (length.kind == LengthKind::Number) {
        return length.value * font_size_px;
    }
    switch (length.unit) {
    case LengthUnit::Px:
        return length.value;
    case LengthUnit::Pt:
        return length.value * 96.0 / 72.0;
    case LengthUnit::Pc:
        return length.value * 16.0;
    case LengthUnit::In:
        return length.value * 96.0;
    case LengthUnit::Cm:
        return length.value * 96.0 / 2.54;
    case LengthUnit::Mm:
        return length.value * 96.0 / 25.4;
    case LengthUnit::Em:
        return length.value * font_size_px;
    case LengthUnit::Rem:
        return length.value * root_font_size_px;
    case LengthUnit::Ex:
        return length.value * font_size_px * 0.5;
    case LengthUnit::Ch:
        return length.value * font_size_px * 0.5;
    case LengthUnit::Percent:
        return 0.0;
    case LengthUnit::Other:
        return 0.0;
    }
    return 0.0;
}

bool font_size_keyword(const std::string &keyword, double &factor) {
    if (keyword == "xx-small") {
        factor = 0.6;
    } else if (keyword == "x-small") {
        factor = 0.75;
    } else if (keyword == "small") {
        factor = 0.833;
    } else if (keyword == "medium") {
        factor = 1.0;
    } else if (keyword == "large") {
        factor = 1.2;
    } else if (keyword == "x-large") {
        factor = 1.5;
    } else if (keyword == "xx-large") {
        factor = 2.0;
    } else if (keyword == "xxx-large") {
        factor = 3.0;
    } else if (keyword == "larger") {
        factor = 1.2;
    } else if (keyword == "smaller") {
        factor = 0.833;
    } else {
        return false;
    }
    return true;
}

void apply_display(ComputedStyle &style, const StyleValue &value) {
    if (value.kind != ValueKind::Keyword) {
        return;
    }
    if (value.keyword == "none") {
        style.display = Display::None;
    } else if (value.keyword == "block" || value.keyword == "table" || value.keyword == "table-row" ||
               value.keyword == "table-cell" || value.keyword == "table-row-group" ||
               value.keyword == "table-header-group" || value.keyword == "table-footer-group" ||
               value.keyword == "table-column" || value.keyword == "table-column-group" ||
               value.keyword == "table-caption" || value.keyword == "flex" || value.keyword == "grid" ||
               value.keyword == "list-item" || value.keyword == "flow-root") {
        style.display = Display::Block;
    } else if (value.keyword == "inline" || value.keyword == "inline-block" || value.keyword == "inline-table" ||
               value.keyword == "inline-flex" || value.keyword == "inline-grid" || value.keyword == "contents" ||
               value.keyword == "ruby" || value.keyword == "ruby-base" || value.keyword == "ruby-text") {
        style.display = Display::Inline;
    }
}

std::vector<std::string> split_whitespace(const std::string &text) {
    std::vector<std::string> parts;
    std::size_t start = 0;
    while (start < text.size()) {
        while (start < text.size() && std::isspace(static_cast<unsigned char>(text[start])) != 0) {
            ++start;
        }
        std::size_t end = start;
        while (end < text.size() && std::isspace(static_cast<unsigned char>(text[end])) == 0) {
            ++end;
        }
        if (end > start) {
            parts.push_back(text.substr(start, end - start));
        }
        start = end;
    }
    return parts;
}

std::optional<ListStyle> parse_list_style_keyword(const std::string &keyword) {
    if (keyword == "none") {
        return ListStyle::None;
    }
    if (keyword == "disc") {
        return ListStyle::Disc;
    }
    if (keyword == "circle") {
        return ListStyle::Circle;
    }
    if (keyword == "square") {
        return ListStyle::Square;
    }
    if (keyword == "decimal") {
        return ListStyle::Decimal;
    }
    if (keyword == "inside" || keyword == "outside") {
        return std::nullopt;
    }
    return ListStyle::Other;
}

void apply_length_value(Length &target, const StyleValue &value) {
    if (value.kind == ValueKind::Auto) {
        target = Length{};
    } else if (value.kind == ValueKind::Length) {
        target = Length{LengthKind::Length, value.number, value.unit};
    } else if (value.kind == ValueKind::Percentage) {
        target = Length{LengthKind::Percentage, value.number, LengthUnit::Percent};
    } else if (value.kind == ValueKind::Number) {
        target = Length{LengthKind::Number, value.number, LengthUnit::Px};
    }
}

std::uint32_t hash_family_name(const std::string &name) {
    std::uint32_t hash = 2166136261U;
    for (const unsigned char c : name) {
        hash ^= c;
        hash *= 16777619U;
    }
    return hash == 0 ? 1U : hash;
}

void apply_font_family(ComputedStyle &style, const std::string &raw_value) {
    std::string full = lower_ascii(trim(raw_value));
    std::string name = full;
    std::string fallback;
    const auto comma = name.find(',');
    if (comma != std::string::npos) {
        fallback = trim(name.substr(comma + 1));
        name = trim(name.substr(0, comma));
    }
    if (name.size() >= 2 &&
        ((name.front() == '\'' && name.back() == '\'') || (name.front() == '"' && name.back() == '"'))) {
        name = name.substr(1, name.size() - 2);
    }
    style.font_family_flags = 0;
    style.family_weight_hint = 0;
    style.family_italic_hint = false;
    if (name.empty()) {
        style.font_family_id = 0;
        return;
    }
    style.font_family_id = hash_family_name(name);

    auto generic_family = [](const std::string &value) -> unsigned char {
        if (value == "serif" || value == "ui-serif") {
            return FamilySerif;
        }
        if (value == "sans-serif" || value == "ui-sans-serif" || value == "system-ui") {
            return FamilySans;
        }
        if (value == "monospace" || value == "ui-monospace") {
            return FamilyMono;
        }
        return 0;
    };
    unsigned char flags = generic_family(name);
    if (flags == 0 && !fallback.empty()) {
        flags = generic_family(fallback);
    }
    style.font_family_flags = flags;

    auto is_alnum = [](unsigned char c) { return std::isalnum(c) != 0; };
    std::vector<std::string> tokens;
    std::string token;
    for (const unsigned char c : name) {
        if (is_alnum(c)) {
            token.push_back(static_cast<char>(c));
        } else if (!token.empty()) {
            tokens.push_back(std::move(token));
            token.clear();
        }
    }
    if (!token.empty()) {
        tokens.push_back(std::move(token));
    }

    for (const auto &part : tokens) {
        if (part == "hea" || part.rfind("heavy", 0) == 0 || part == "black" || part == "blk") {
            style.family_weight_hint = std::max(style.family_weight_hint, 800);
        } else if (part.rfind("semibold", 0) == 0 || part.rfind("demibold", 0) == 0 || part == "demi" ||
                   part == "dem" || part.rfind("semi", 0) == 0) {
            style.family_weight_hint = std::max(style.family_weight_hint, 600);
        } else if (part.find("bold") != std::string::npos) {
            style.family_weight_hint = std::max(style.family_weight_hint, 700);
        } else if (part.rfind("medium", 0) == 0 || part == "med") {
            style.family_weight_hint = std::max(style.family_weight_hint, 500);
        } else if (part.rfind("book", 0) == 0 || part.rfind("regular", 0) == 0 || part == "normal") {
            style.family_weight_hint = std::max(style.family_weight_hint, 400);
        } else if (part.rfind("light", 0) == 0 || part == "thin" || part == "hairline") {
            style.family_weight_hint = std::max(style.family_weight_hint, 300);
        }
        if (part.find("italic") != std::string::npos || part.find("oblique") != std::string::npos) {
            style.family_italic_hint = true;
        }
    }
}

void apply_line_height(ComputedStyle &style, const StyleValue &value) {
    if (value.kind == ValueKind::Auto || (value.kind == ValueKind::Keyword && value.keyword == "normal")) {
        style.line_height = Length{};
    } else if (value.kind == ValueKind::Number) {
        style.line_height = Length{LengthKind::Number, value.number, LengthUnit::Px};
    } else if (value.kind == ValueKind::Percentage) {
        style.line_height = Length{LengthKind::Percentage, value.number, LengthUnit::Percent};
    } else if (value.kind == ValueKind::Length) {
        style.line_height = Length{LengthKind::Length, value.number, value.unit};
    }
}

void apply_text_align(ComputedStyle &style, const StyleValue &value) {
    if (value.kind != ValueKind::Keyword) {
        return;
    }
    if (value.keyword == "center") {
        style.text_align = TextAlign::Center;
    } else if (value.keyword == "right" || value.keyword == "end") {
        style.text_align = TextAlign::End;
    } else if (value.keyword == "justify") {
        style.text_align = TextAlign::Justify;
    } else {
        style.text_align = TextAlign::Start;
    }
}

void apply_position(ComputedStyle &style, const StyleValue &value) {
    if (value.kind != ValueKind::Keyword) {
        return;
    }
    if (value.keyword == "relative" || value.keyword == "sticky") {
        style.position = Position::Relative;
    } else if (value.keyword == "absolute") {
        style.position = Position::Absolute;
    } else if (value.keyword == "fixed") {
        style.position = Position::Fixed;
    } else {
        style.position = Position::Static;
    }
}

void apply_margin_value(StyleState &state, const std::string &raw_value) {
    const auto parts = split_whitespace(raw_value);
    if (parts.empty()) {
        return;
    }
    std::vector<StyleValue> values;
    values.reserve(parts.size());
    for (const auto &part : parts) {
        values.push_back(parse_value_text(part));
    }
    auto top = values[0];
    auto bottom = values[0];
    if (values.size() == 2) {
        bottom = values[0];
    } else if (values.size() == 3) {
        bottom = values[2];
    } else if (values.size() >= 4) {
        bottom = values[2];
    }
    state.margin_top = top;
    state.margin_bottom = bottom;
}

bool is_font_size_keyword_value(const StyleValue &value) {
    if (value.kind != ValueKind::Keyword) {
        return value.kind == ValueKind::Length || value.kind == ValueKind::Percentage;
    }
    double factor = 1.0;
    return font_size_keyword(value.keyword, factor);
}

bool parse_font_weight_token(const std::string &token, int &weight) {
    if (token == "bold") {
        weight = 700;
        return true;
    }
    if (token == "normal") {
        weight = 400;
        return true;
    }
    if (token == "bolder" || token == "lighter") {
        return false;
    }
    const auto value = parse_value_text(token);
    if (value.kind != ValueKind::Number || value.number < 1.0 || value.number > 1000.0) {
        return false;
    }
    weight = static_cast<int>(value.number);
    return true;
}

void apply_font_shorthand(StyleState &state, const std::string &raw_value) {
    const auto lower = lower_ascii(trim(raw_value));
    for (const char *system_font : {"caption", "icon", "menu", "message-box", "small-caption", "status-bar"}) {
        if (lower == system_font) {
            return;
        }
    }

    const auto parts = split_whitespace(raw_value);
    FontStyle style = FontStyle::Normal;
    int weight = 400;
    std::optional<StyleValue> size;
    std::optional<StyleValue> line_height;
    std::string family;
    bool saw_size = false;
    for (const auto &part : parts) {
        std::string token = lower_ascii(part);
        if (!saw_size) {
            std::string size_token = token;
            const auto slash = token.find('/');
            if (slash != std::string::npos) {
                size_token = token.substr(0, slash);
                const std::string height_token = token.substr(slash + 1);
                if (!height_token.empty()) {
                    line_height = parse_value_text(height_token);
                }
            }
            const auto value = parse_value_text(size_token);
            if (is_font_size_keyword_value(value)) {
                size = value;
                saw_size = true;
                continue;
            }
        }
        if (saw_size) {
            if (!family.empty()) {
                family.push_back(' ');
            }
            family += part;
            continue;
        }
        if (token == "italic" || token == "oblique") {
            style = FontStyle::Italic;
        } else if (token == "bolder") {
            const int inherited = state.parent != nullptr ? state.parent->font_weight : state.style.font_weight;
            weight = std::min(900, inherited + 300);
        } else if (token == "lighter") {
            const int inherited = state.parent != nullptr ? state.parent->font_weight : state.style.font_weight;
            weight = std::max(100, inherited - 300);
        } else {
            int parsed_weight = 0;
            if (parse_font_weight_token(token, parsed_weight)) {
                weight = parsed_weight;
            }
        }
    }
    if (!size.has_value()) {
        return;
    }
    state.style.font_style = style;
    state.style.font_weight = weight;
    state.font_size = *size;
    if (!family.empty()) {
        apply_font_family(state.style, family);
    }
    if (line_height.has_value()) {
        apply_line_height(state.style, *line_height);
    }
}

void apply_list_style_shorthand(StyleState &state, const std::string &raw_value) {
    for (const auto &part : split_whitespace(raw_value)) {
        const std::string token = lower_ascii(part);
        if (token == "inside" || token == "outside" || token.rfind("url(", 0) == 0) {
            continue;
        }
        if (const auto parsed = parse_list_style_keyword(token); parsed.has_value()) {
            state.style.list_style = *parsed;
            return;
        }
    }
}

void apply_text_decoration_value(StyleState &state, const std::string &raw_value) {
    for (const auto &part : split_whitespace(raw_value)) {
        const std::string token = lower_ascii(part);
        if (token == "none") {
            state.style.line_through = false;
        } else if (token == "line-through") {
            state.style.line_through = true;
        }
    }
}

std::optional<std::string> resolve_vars(std::string_view value, const CustomProperties *properties, int depth) {
    if (depth > 16) {
        return std::nullopt;
    }
    if (!contains_var(value)) {
        return std::string(value);
    }

    const std::string lowered = lower_ascii(std::string(value));
    std::string out;
    std::size_t i = 0;
    while (i < value.size()) {
        const auto pos = lowered.find("var(", i);
        if (pos == std::string::npos) {
            out.append(value.substr(i));
            break;
        }
        out.append(value.substr(i, pos - i));

        const std::size_t open = pos + 3;
        std::size_t j = open + 1;
        int parens = 1;
        char quote = '\0';
        for (; j < value.size() && parens > 0; ++j) {
            const char c = value[j];
            if (quote != '\0') {
                if (c == '\\' && j + 1 < value.size()) {
                    ++j;
                } else if (c == quote) {
                    quote = '\0';
                }
                continue;
            }
            if (c == '\'' || c == '"') {
                quote = c;
            } else if (c == '(') {
                ++parens;
            } else if (c == ')') {
                --parens;
            }
        }
        if (parens != 0) {
            return std::nullopt;
        }

        const std::size_t inner_begin = open + 1;
        const std::size_t inner_end = j - 1;
        std::size_t comma = std::string::npos;
        int inner_depth = 0;
        quote = '\0';
        for (std::size_t k = inner_begin; k < inner_end; ++k) {
            const char c = value[k];
            if (quote != '\0') {
                if (c == '\\' && k + 1 < inner_end) {
                    ++k;
                } else if (c == quote) {
                    quote = '\0';
                }
                continue;
            }
            if (c == '\'' || c == '"') {
                quote = c;
            } else if (c == '(') {
                ++inner_depth;
            } else if (c == ')') {
                --inner_depth;
            } else if (c == ',' && inner_depth == 0) {
                comma = k;
                break;
            }
        }

        const std::string name = trim(
            std::string(value.substr(inner_begin, (comma == std::string::npos ? inner_end : comma) - inner_begin)));
        std::optional<std::string> replacement;
        if (!name.empty() && name.rfind("--", 0) == 0 && properties != nullptr) {
            const auto it = properties->find(name);
            if (it != properties->end()) {
                replacement = resolve_vars(it->second, properties, depth + 1);
            }
        }
        if (!replacement.has_value() && comma != std::string::npos) {
            const std::string fallback = trim(std::string(value.substr(comma + 1, inner_end - comma - 1)));
            replacement = resolve_vars(fallback, properties, depth + 1);
        }
        if (!replacement.has_value()) {
            return std::nullopt;
        }
        out += *replacement;
        i = j;
    }
    return out;
}

void apply_wide_keyword(StyleState &state, Property property, WideKeyword keyword) {
    if (state.parent == nullptr) {
        return;
    }
    const ComputedStyle initial;
    const ComputedStyle *source = &initial;
    if (keyword == WideKeyword::Inherit || (keyword == WideKeyword::Unset && inherited_property(property))) {
        source = state.parent;
    } else if (keyword == WideKeyword::Revert) {
        source = &state.ua_style;
    }

    switch (property) {
    case Property::Display:
        state.style.display = source->display;
        break;
    case Property::Visibility:
        state.style.visibility = source->visibility;
        break;
    case Property::FontStyle:
        state.style.font_style = source->font_style;
        break;
    case Property::FontWeight:
        state.style.font_weight = source->font_weight;
        break;
    case Property::FontSize:
        state.style.font_size_px = source->font_size_px;
        state.font_size.reset();
        break;
    case Property::Margin:
        state.style.margin_top = source->margin_top;
        state.margin_top.reset();
        state.style.margin_bottom = source->margin_bottom;
        state.margin_bottom.reset();
        break;
    case Property::MarginTop:
        state.style.margin_top = source->margin_top;
        state.margin_top.reset();
        break;
    case Property::MarginBottom:
        state.style.margin_bottom = source->margin_bottom;
        state.margin_bottom.reset();
        break;
    case Property::Font:
        state.style.font_style = source->font_style;
        state.style.font_weight = source->font_weight;
        state.style.font_size_px = source->font_size_px;
        state.style.line_height = source->line_height;
        state.style.font_family_id = source->font_family_id;
        state.style.font_family_flags = source->font_family_flags;
        state.style.family_weight_hint = source->family_weight_hint;
        state.style.family_italic_hint = source->family_italic_hint;
        state.font_size.reset();
        break;
    case Property::FontFamily:
        state.style.font_family_id = source->font_family_id;
        state.style.font_family_flags = source->font_family_flags;
        state.style.family_weight_hint = source->family_weight_hint;
        state.style.family_italic_hint = source->family_italic_hint;
        break;
    case Property::LineHeight:
        state.style.line_height = source->line_height;
        break;
    case Property::TextAlign:
        state.style.text_align = source->text_align;
        break;
    case Property::TextIndent:
        state.style.text_indent = source->text_indent;
        break;
    case Property::Position:
        state.style.position = source->position;
        break;
    case Property::Left:
        state.style.left = source->left;
        break;
    case Property::Right:
        state.style.right = source->right;
        break;
    case Property::Top:
        state.style.top = source->top;
        break;
    case Property::Bottom:
        state.style.bottom = source->bottom;
        break;
    case Property::Width:
        state.style.width = source->width;
        break;
    case Property::Height:
        state.style.height = source->height;
        break;
    case Property::WhiteSpace:
        state.style.white_space = source->white_space;
        break;
    case Property::TextTransform:
        state.style.text_transform = source->text_transform;
        break;
    case Property::ListStyle:
    case Property::ListStyleType:
        state.style.list_style = source->list_style;
        break;
    case Property::TextDecoration:
    case Property::TextDecorationLine:
        state.style.line_through = source->line_through;
        break;
    case Property::VerticalAlign:
        state.style.vertical_align = source->vertical_align;
        break;
    default:
        break;
    }
}

void apply_style_value(StyleState &state, Property property, const StyleValue &value, const std::string &raw_value) {
    if (const auto keyword = wide_keyword(value); keyword != WideKeyword::None) {
        apply_wide_keyword(state, property, keyword);
        return;
    }
    switch (property) {
    case Property::Display:
        apply_display(state.style, value);
        break;
    case Property::Visibility:
        if (value.kind == ValueKind::Keyword) {
            state.style.visibility =
                (value.keyword == "hidden" || value.keyword == "collapse") ? Visibility::Hidden : Visibility::Visible;
        }
        break;
    case Property::FontStyle:
        if (value.kind == ValueKind::Keyword) {
            state.style.font_style =
                (value.keyword == "italic" || value.keyword == "oblique") ? FontStyle::Italic : FontStyle::Normal;
        }
        break;
    case Property::FontWeight:
        if (value.kind == ValueKind::Keyword) {
            if (value.keyword == "bold") {
                state.style.font_weight = 700;
            } else if (value.keyword == "normal") {
                state.style.font_weight = 400;
            } else if (value.keyword == "bolder") {
                const int inherited = state.parent != nullptr ? state.parent->font_weight : state.style.font_weight;
                state.style.font_weight = std::min(900, inherited + 300);
            } else if (value.keyword == "lighter") {
                const int inherited = state.parent != nullptr ? state.parent->font_weight : state.style.font_weight;
                state.style.font_weight = std::max(100, inherited - 300);
            }
        } else if (value.kind == ValueKind::Number) {
            state.style.font_weight = static_cast<int>(value.number);
        }
        break;
    case Property::FontSize:
        state.font_size = value;
        break;
    case Property::FontFamily:
        apply_font_family(state.style, raw_value);
        break;
    case Property::LineHeight:
        apply_line_height(state.style, value);
        break;
    case Property::TextAlign:
        apply_text_align(state.style, value);
        break;
    case Property::TextIndent:
        apply_length_value(state.style.text_indent, value);
        break;
    case Property::Position:
        apply_position(state.style, value);
        break;
    case Property::Left:
        apply_length_value(state.style.left, value);
        break;
    case Property::Right:
        apply_length_value(state.style.right, value);
        break;
    case Property::Top:
        apply_length_value(state.style.top, value);
        break;
    case Property::Bottom:
        apply_length_value(state.style.bottom, value);
        break;
    case Property::Width:
        apply_length_value(state.style.width, value);
        break;
    case Property::Height:
        apply_length_value(state.style.height, value);
        break;
    case Property::Margin:
        apply_margin_value(state, raw_value);
        break;
    case Property::MarginTop:
        state.margin_top = value;
        break;
    case Property::MarginBottom:
        state.margin_bottom = value;
        break;
    case Property::WhiteSpace:
        if (value.kind == ValueKind::Keyword) {
            if (value.keyword == "pre") {
                state.style.white_space = WhiteSpace::Pre;
            } else if (value.keyword == "pre-wrap") {
                state.style.white_space = WhiteSpace::PreWrap;
            } else if (value.keyword == "pre-line") {
                state.style.white_space = WhiteSpace::PreLine;
            } else if (value.keyword == "break-spaces") {
                state.style.white_space = WhiteSpace::BreakSpaces;
            } else if (value.keyword == "nowrap") {
                state.style.white_space = WhiteSpace::Nowrap;
            } else {
                state.style.white_space = WhiteSpace::Normal;
            }
        }
        break;
    case Property::TextTransform:
        if (value.kind == ValueKind::Keyword) {
            if (value.keyword == "uppercase") {
                state.style.text_transform = TextTransform::Uppercase;
            } else if (value.keyword == "lowercase") {
                state.style.text_transform = TextTransform::Lowercase;
            } else if (value.keyword == "capitalize") {
                state.style.text_transform = TextTransform::Capitalize;
            } else if (value.keyword == "none") {
                state.style.text_transform = TextTransform::None;
            }
        }
        break;
    case Property::ListStyle:
        apply_list_style_shorthand(state, raw_value);
        break;
    case Property::ListStyleType:
        if (value.kind == ValueKind::Keyword) {
            if (const auto parsed = parse_list_style_keyword(value.keyword); parsed.has_value()) {
                state.style.list_style = *parsed;
            }
        }
        break;
    case Property::Font:
        apply_font_shorthand(state, raw_value);
        break;
    case Property::TextDecoration:
    case Property::TextDecorationLine:
        apply_text_decoration_value(state, raw_value);
        break;
    case Property::VerticalAlign:
        if (value.kind == ValueKind::Keyword) {
            if (value.keyword == "super") {
                state.style.vertical_align = VerticalAlign::Super;
            } else if (value.keyword == "sub") {
                state.style.vertical_align = VerticalAlign::Sub;
            } else if (value.keyword == "baseline") {
                state.style.vertical_align = VerticalAlign::Baseline;
            }
        }
        break;
    default:
        break;
    }
}

void apply_ua_defaults(std::string_view tag, ComputedStyle &style, double parent_font_size) {
    style.display = Display::Inline;
    style.margin_top = Length{};
    style.margin_bottom = Length{};
    // vertical-align, position and box offsets are not inherited.
    style.vertical_align = VerticalAlign::Baseline;
    style.position = Position::Static;
    style.left = Length{};
    style.right = Length{};
    style.top = Length{};
    style.bottom = Length{};
    style.width = Length{};
    style.height = Length{};

    auto block = [&style]() { style.display = Display::Block; };
    auto font_size = [&style, parent_font_size](double factor) { style.font_size_px = parent_font_size * factor; };

    if (tag == "html" || tag == "body" || tag == "div" || tag == "p" || tag == "dl" || tag == "dt" || tag == "dd" ||
        tag == "blockquote" || tag == "figure" || tag == "figcaption" || tag == "section" || tag == "article" ||
        tag == "aside" || tag == "header" || tag == "footer" || tag == "nav" || tag == "main" || tag == "address" ||
        tag == "center" || tag == "form" || tag == "fieldset" || tag == "legend" || tag == "ul" || tag == "ol" ||
        tag == "li" || tag == "pre" || tag == "table" || tag == "thead" || tag == "tbody" || tag == "tfoot" ||
        tag == "tr" || tag == "td" || tag == "th" || tag == "caption" || tag == "hr" || tag == "h1" || tag == "h2" ||
        tag == "h3" || tag == "h4" || tag == "h5" || tag == "h6") {
        block();
    }
    if (tag == "head" || tag == "script" || tag == "style" || tag == "title" || tag == "meta" || tag == "link" ||
        tag == "base" || tag == "template" || tag == "noscript") {
        style.display = Display::None;
    }
    if (tag == "br") {
        style.display = Display::Inline;
    }

    if (tag == "h1" || tag == "h2" || tag == "h3" || tag == "h4" || tag == "h5" || tag == "h6" || tag == "b" ||
        tag == "strong" || tag == "th") {
        style.font_weight = 700;
    }
    if (tag == "i" || tag == "em" || tag == "cite" || tag == "var" || tag == "dfn" || tag == "address") {
        style.font_style = FontStyle::Italic;
    }
    if (tag == "pre" || tag == "textarea") {
        style.white_space = WhiteSpace::Pre;
    }
    if (tag == "ul" || tag == "menu" || tag == "dir") {
        style.list_style = ListStyle::Disc;
    } else if (tag == "ol") {
        style.list_style = ListStyle::Decimal;
    }
    if (tag == "h1") {
        font_size(2.0);
        style.margin_top = Length{LengthKind::Length, 0.67, LengthUnit::Em};
        style.margin_bottom = style.margin_top;
    } else if (tag == "h2") {
        font_size(1.5);
        style.margin_top = Length{LengthKind::Length, 0.83, LengthUnit::Em};
        style.margin_bottom = style.margin_top;
    } else if (tag == "h3") {
        font_size(1.17);
        style.margin_top = Length{LengthKind::Length, 1.0, LengthUnit::Em};
        style.margin_bottom = style.margin_top;
    } else if (tag == "h4") {
        style.margin_top = Length{LengthKind::Length, 1.33, LengthUnit::Em};
        style.margin_bottom = style.margin_top;
    } else if (tag == "h5") {
        font_size(0.83);
        style.margin_top = Length{LengthKind::Length, 1.67, LengthUnit::Em};
        style.margin_bottom = style.margin_top;
    } else if (tag == "h6") {
        font_size(0.67);
        style.margin_top = Length{LengthKind::Length, 2.33, LengthUnit::Em};
        style.margin_bottom = style.margin_top;
    } else if (tag == "p" || tag == "dl" || tag == "ul" || tag == "ol" || tag == "pre") {
        style.margin_top = Length{LengthKind::Length, 1.0, LengthUnit::Em};
        style.margin_bottom = style.margin_top;
    } else if (tag == "blockquote") {
        style.margin_top = Length{LengthKind::Length, 1.0, LengthUnit::Em};
        style.margin_bottom = style.margin_top;
    } else if (tag == "hr") {
        style.margin_top = Length{LengthKind::Length, 0.5, LengthUnit::Em};
        style.margin_bottom = style.margin_top;
    } else if (tag == "small") {
        font_size(0.833);
    } else if (tag == "big") {
        font_size(1.2);
    } else if (tag == "sub" || tag == "sup") {
        font_size(0.833);
        style.vertical_align = tag == "sup" ? VerticalAlign::Super : VerticalAlign::Sub;
    }
    if (tag == "del" || tag == "s" || tag == "strike") {
        style.line_through = true;
    }
}

bool media_query_matches(std::string_view query, std::string_view target) {
    const auto text = trim(std::string(query));
    if (text.empty()) {
        return true;
    }

    // Only the prelude before the first feature expression decides the media
    // type. Features such as `(min-width: 40em)` cannot be evaluated without a
    // viewport, so they are treated as matching.
    bool negated = false;
    bool saw_type = false;
    std::string media_type;
    std::size_t i = 0;
    while (i < text.size()) {
        while (i < text.size() && std::isspace(static_cast<unsigned char>(text[i])) != 0) {
            ++i;
        }
        if (i >= text.size() || text[i] == '(') {
            break;
        }
        std::size_t end = i;
        while (end < text.size() && std::isspace(static_cast<unsigned char>(text[end])) == 0 && text[end] != '(') {
            ++end;
        }
        const std::string token = lower_ascii(text.substr(i, end - i));
        if (token == "not") {
            negated = true;
        } else if (token != "only" && token != "and" && !saw_type) {
            media_type = token;
            saw_type = true;
        }
        i = end;
    }

    const std::string wanted = lower_ascii(std::string(target));
    bool matches = !saw_type || media_type == "all" || media_type == wanted;
    if (negated) {
        matches = !matches;
    }
    return matches;
}

// @supports conditions are evaluated structurally. Every feature query is
// treated as supported, because the engine implements a subset of CSS and
// cannot reliably answer for the rest; `not` therefore turns the common
// fallback pattern off.
class SupportsCondition {
  public:
    explicit SupportsCondition(std::string_view text) : text_(lower_ascii(trim(std::string(text)))) {}

    [[nodiscard]] bool allows() const {
        auto self = *this;
        if (self.text_.empty()) {
            return true;
        }
        const bool result = self.parse_or();
        return result;
    }

  private:
    std::string text_;
    std::size_t pos_ = 0;

    void skip_space() {
        while (pos_ < text_.size() && std::isspace(static_cast<unsigned char>(text_[pos_])) != 0) {
            ++pos_;
        }
    }

    bool consume_word(std::string_view word) {
        skip_space();
        if (text_.compare(pos_, word.size(), word) != 0) {
            return false;
        }
        const std::size_t end = pos_ + word.size();
        if (end < text_.size() &&
            (std::isalnum(static_cast<unsigned char>(text_[end])) != 0 || text_[end] == '-' || text_[end] == '_')) {
            return false;
        }
        pos_ = end;
        return true;
    }

    void skip_balanced() {
        if (pos_ >= text_.size() || text_[pos_] != '(') {
            return;
        }
        int depth = 1;
        char quote = '\0';
        ++pos_;
        while (pos_ < text_.size() && depth > 0) {
            const char c = text_[pos_++];
            if (quote != '\0') {
                if (c == '\\' && pos_ < text_.size()) {
                    ++pos_;
                } else if (c == quote) {
                    quote = '\0';
                }
                continue;
            }
            if (c == '\'' || c == '"') {
                quote = c;
            } else if (c == '(') {
                ++depth;
            } else if (c == ')') {
                --depth;
            }
        }
    }

    bool parse_or() {
        bool value = parse_and();
        while (consume_word("or")) {
            const bool rhs = parse_and();
            value = value || rhs;
        }
        return value;
    }

    bool parse_and() {
        bool value = parse_unary();
        while (consume_word("and")) {
            const bool rhs = parse_unary();
            value = value && rhs;
        }
        return value;
    }

    bool parse_unary() {
        skip_space();
        if (consume_word("not")) {
            return !parse_unary();
        }
        if (pos_ < text_.size() && text_[pos_] == '(') {
            skip_balanced();
            return true;
        }
        while (pos_ < text_.size() && (std::isalnum(static_cast<unsigned char>(text_[pos_])) != 0 ||
                                       text_[pos_] == '-' || text_[pos_] == '_')) {
            ++pos_;
        }
        skip_space();
        if (pos_ < text_.size() && text_[pos_] == '(') {
            skip_balanced();
        }
        return true;
    }
};

std::vector<std::string_view> split_media_queries(std::string_view text) {
    std::vector<std::string_view> queries;
    std::size_t depth = 0;
    std::size_t start = 0;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '(') {
            ++depth;
        } else if (text[i] == ')' && depth > 0) {
            --depth;
        } else if (text[i] == ',' && depth == 0) {
            queries.push_back(text.substr(start, i - start));
            start = i + 1;
        }
    }
    queries.push_back(text.substr(start));
    return queries;
}

class CssSheet {
  public:
    CssSheet(const std::string &css, const std::string &source) : text_(css) {
        parser_ = lxb_css_parser_create();
        if (parser_ == nullptr) {
            fail("Cannot create CSS parser");
        }
        if (lxb_css_parser_init(parser_, nullptr) != LXB_STATUS_OK) {
            fail("Cannot initialize CSS parser");
        }
        lxb_css_parser_selectors_init(parser_);
        sheet_ = lxb_css_stylesheet_create(nullptr);
        if (sheet_ == nullptr) {
            fail("Cannot create stylesheet");
        }
        if (lxb_css_stylesheet_parse(sheet_, parser_, reinterpret_cast<const lxb_char_t *>(css.data()), css.size()) !=
            LXB_STATUS_OK) {
            fail("Cannot parse CSS stylesheet: " + source);
        }
    }

    ~CssSheet() {
        if (sheet_ != nullptr) {
            lxb_css_stylesheet_destroy(sheet_, true);
        }
        if (parser_ != nullptr) {
            lxb_css_parser_selectors_destroy(parser_);
            lxb_css_parser_destroy(parser_, true);
        }
    }

    CssSheet(const CssSheet &) = delete;
    CssSheet &operator=(const CssSheet &) = delete;

    [[nodiscard]] lxb_css_rule_t *root() const {
        return sheet_ != nullptr ? sheet_->root : nullptr;
    }

    [[nodiscard]] const std::string &text() const {
        return text_;
    }

  private:
    std::string text_;
    lxb_css_parser_t *parser_ = nullptr;
    lxb_css_stylesheet_t *sheet_ = nullptr;
};

} // namespace

bool media_query_allows(std::string_view query, std::string_view target) {
    for (const auto part : split_media_queries(query)) {
        if (media_query_matches(part, target)) {
            return true;
        }
    }
    return false;
}

struct StyleResolver::Impl {
    explicit Impl(double base) : base_font_size(base) {}
    ~Impl() {
        if (selectors != nullptr) {
            lxb_selectors_destroy(selectors, true);
        }
        if (inline_parser != nullptr) {
            lxb_css_parser_destroy(inline_parser, true);
        }
        if (inline_memory != nullptr) {
            lxb_css_memory_destroy(inline_memory, true);
        }
    }

    double base_font_size = 16.0;
    std::vector<std::unique_ptr<CssSheet>> sheets;
    std::unordered_map<const lxb_dom_node_t *, std::vector<MatchedDecl>> matched;
    std::unordered_map<const lxb_dom_node_t *, std::vector<StyleDecl>> inline_styles;
    // Stable storage for parsed rule declarations; MatchedDecl points here.
    std::deque<std::vector<StyleDecl>> rule_declarations;
    std::unordered_set<std::string> ignored_properties;
    lxb_selectors_t *selectors = nullptr;
    lxb_css_parser_t *inline_parser = nullptr;
    lxb_css_memory_t *inline_memory = nullptr;
    std::size_t order = 0;
    // Reused by match_element for tag/id/class lookups. One buffer is enough
    // because selector matching never re-enters match_element.
    std::string scratch_;

    void ensure_inline_parser() {
        if (inline_parser == nullptr) {
            inline_parser = lxb_css_parser_create();
            if (inline_parser == nullptr || lxb_css_parser_init(inline_parser, nullptr) != LXB_STATUS_OK) {
                fail("Cannot initialize inline CSS parser");
            }
            inline_memory = lxb_css_memory_create();
            if (inline_memory == nullptr || lxb_css_memory_init(inline_memory, 256) != LXB_STATUS_OK) {
                fail("Cannot initialize inline CSS memory");
            }
            inline_parser->memory = inline_memory;
        }
    }

    void ensure_selectors() {
        if (selectors == nullptr) {
            selectors = lxb_selectors_create();
            if (selectors == nullptr || lxb_selectors_init(selectors) != LXB_STATUS_OK) {
                fail("Cannot initialize CSS selector engine");
            }
        }
    }

    struct MatchContext {
        Impl *impl = nullptr;
        const std::vector<StyleDecl> *declarations = nullptr;
        std::size_t order = 0;
        int origin = 1;
    };

    // Every style rule is indexed by the rightmost simple selector of each
    // comma-separated selector. Rules are never dropped: a rule lands in the
    // tag, id, class or universal bucket according to what its rightmost
    // compound selector can match. Matching then tests only the candidates
    // for a node instead of walking the whole tree once per rule.
    struct RuleEntry {
        const std::vector<StyleDecl> *declarations = nullptr;
        std::size_t order = 0;
        int origin = 1;
        const lxb_css_selector_list_t *selector = nullptr;
    };

    struct RuleIndex {
        std::unordered_map<std::string, std::vector<RuleEntry>> by_tag;
        std::unordered_map<std::string, std::vector<RuleEntry>> by_id;
        std::unordered_map<std::string, std::vector<RuleEntry>> by_class;
        std::vector<RuleEntry> universal;

        void clear() {
            by_tag.clear();
            by_id.clear();
            by_class.clear();
            universal.clear();
        }
    };

    RuleIndex index;

    static std::string selector_name(const lxb_css_selector_t *selector) {
        if (selector == nullptr || selector->name.data == nullptr || selector->name.length == 0) {
            return {};
        }
        return std::string(reinterpret_cast<const char *>(selector->name.data), selector->name.length);
    }

    void index_selector(const lxb_css_selector_list_t *selector, const RuleEntry &entry) {
        const auto *last = selector != nullptr ? selector->last : nullptr;
        if (last == nullptr) {
            return;
        }
        // Namespaced selectors and anything that is not a plain tag/id/class
        // stay in the universal bucket. This is conservative: they are still
        // matched against every element, so no feature is lost.
        if (last->ns.length != 0) {
            index.universal.push_back(entry);
            return;
        }
        switch (last->type) {
        case LXB_CSS_SELECTOR_TYPE_ELEMENT: {
            std::string name = lower_ascii(selector_name(last));
            if (name.empty()) {
                index.universal.push_back(entry);
            } else {
                index.by_tag[std::move(name)].push_back(entry);
            }
            break;
        }
        case LXB_CSS_SELECTOR_TYPE_ID: {
            std::string name = selector_name(last);
            if (name.empty()) {
                index.universal.push_back(entry);
            } else {
                index.by_id[std::move(name)].push_back(entry);
            }
            break;
        }
        case LXB_CSS_SELECTOR_TYPE_CLASS: {
            std::string name = selector_name(last);
            if (name.empty()) {
                index.universal.push_back(entry);
            } else {
                index.by_class[std::move(name)].push_back(entry);
            }
            break;
        }
        default:
            index.universal.push_back(entry);
            break;
        }
    }

    void match_entry(lxb_dom_node_t *node, const RuleEntry &entry) {
        if (entry.selector == nullptr || entry.declarations == nullptr) {
            return;
        }
        MatchContext context{this, entry.declarations, entry.order, entry.origin};
        lxb_selectors_match_node(selectors, node, entry.selector, match_callback, &context);
    }

    static void node_tag_into(lxb_dom_node_t *node, std::string &out) {
        out.clear();
        std::size_t length = 0;
        const auto *name = lxb_dom_element_local_name(lxb_dom_interface_element(node), &length);
        if (name == nullptr || length == 0) {
            return;
        }
        out.assign(reinterpret_cast<const char *>(name), length);
        for (auto &c : out) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
    }

    static std::optional<std::string_view> node_attr(lxb_dom_node_t *node, const char *name, std::size_t length) {
        std::size_t value_length = 0;
        const auto *value = lxb_dom_element_get_attribute(
            lxb_dom_interface_element(node), reinterpret_cast<const lxb_char_t *>(name), length, &value_length);
        if (value == nullptr) {
            return std::nullopt;
        }
        return std::string_view(reinterpret_cast<const char *>(value), value_length);
    }

    void match_element(lxb_dom_node_t *node) {
        for (const auto &entry : index.universal) {
            match_entry(node, entry);
        }
        node_tag_into(node, scratch_);
        if (!scratch_.empty()) {
            const auto bucket = index.by_tag.find(scratch_);
            if (bucket != index.by_tag.end()) {
                for (const auto &entry : bucket->second) {
                    match_entry(node, entry);
                }
            }
        }
        if (const auto id = node_attr(node, "id", 2); id.has_value() && !id->empty()) {
            scratch_.assign(*id);
            const auto bucket = index.by_id.find(scratch_);
            if (bucket != index.by_id.end()) {
                for (const auto &entry : bucket->second) {
                    match_entry(node, entry);
                }
            }
        }
        if (const auto classes = node_attr(node, "class", 5); classes.has_value()) {
            std::string_view text = *classes;
            std::size_t start = 0;
            while (start < text.size()) {
                while (start < text.size() && std::isspace(static_cast<unsigned char>(text[start])) != 0) {
                    ++start;
                }
                std::size_t end = start;
                while (end < text.size() && std::isspace(static_cast<unsigned char>(text[end])) == 0) {
                    ++end;
                }
                if (end > start) {
                    scratch_.assign(text.substr(start, end - start));
                    const auto bucket = index.by_class.find(scratch_);
                    if (bucket != index.by_class.end()) {
                        for (const auto &entry : bucket->second) {
                            match_entry(node, entry);
                        }
                    }
                }
                start = end;
            }
        }
    }

    void match_tree(lxb_dom_node_t *node) {
        if (node == nullptr) {
            return;
        }
        if (node->type == LXB_DOM_NODE_TYPE_ELEMENT) {
            match_element(node);
        }
        for (auto *child = node->first_child; child != nullptr; child = child->next) {
            match_tree(child);
        }
    }

    static lxb_status_t match_callback(lxb_dom_node_t *node, lxb_css_selector_specificity_t specificity, void *ctx) {
        auto *context = static_cast<MatchContext *>(ctx);
        if (node == nullptr || context == nullptr || context->declarations == nullptr) {
            return LXB_STATUS_OK;
        }
        auto &target = context->impl->matched[node];
        target.reserve(target.size() + context->declarations->size());
        for (const auto &declaration : *context->declarations) {
            MatchedDecl matched_decl;
            matched_decl.important = declaration.important;
            matched_decl.origin = context->origin;
            matched_decl.specificity = specificity;
            matched_decl.order = context->order;
            matched_decl.declaration = &declaration;
            target.push_back(matched_decl);
        }
        return LXB_STATUS_OK;
    }

    void process_rule_list(lxb_css_rule_list_t *list, int origin, const std::string *source) {
        if (list == nullptr) {
            return;
        }
        for (lxb_css_rule_t *rule = list->first; rule != nullptr; rule = rule->next) {
            if (rule->type == LXB_CSS_RULE_STYLE) {
                auto *style = lxb_css_rule_style(rule);
                auto declarations = parse_declaration_list(style->declarations);
                if (declarations.empty() || style->selector == nullptr) {
                    continue;
                }
                rule_declarations.push_back(std::move(declarations));
                const std::size_t rule_order = order++;
                RuleEntry entry{&rule_declarations.back(), rule_order, origin, nullptr};
                for (auto *selector = style->selector; selector != nullptr; selector = selector->next) {
                    entry.selector = selector;
                    index_selector(selector, entry);
                }
            } else if (rule->type == LXB_CSS_RULE_AT_RULE) {
                auto *at = lxb_css_rule_at(rule);
                if (at->type == LXB_CSS_AT_RULE_MEDIA) {
                    // lexbor does not serialize a media prelude, so read it
                    // from the original stylesheet using the recorded offsets.
                    std::string prelude;
                    if (source != nullptr && at->prelude_end > at->prelude_begin && at->prelude_end <= source->size()) {
                        prelude = source->substr(at->prelude_begin, at->prelude_end - at->prelude_begin);
                    }
                    if (media_query_allows(prelude) && at->u.media != nullptr) {
                        process_rule_list(at->u.media->block, origin, source);
                    }
                } else if (at->type == LXB_CSS_AT_RULE__CUSTOM && at->u.custom != nullptr &&
                           at->u.custom->block != nullptr) {
                    const auto &custom = *at->u.custom;
                    std::string name(reinterpret_cast<const char *>(custom.name.data), custom.name.length);
                    name = lower_ascii(trim(name));
                    if (!name.empty() && name.front() == '@') {
                        name.erase(0, 1);
                    }
                    if (name == "supports") {
                        const std::string prelude(reinterpret_cast<const char *>(custom.prelude.data),
                                                  custom.prelude.length);
                        if (SupportsCondition(prelude).allows()) {
                            process_rule_list(custom.block, origin, source);
                        }
                    }
                }
            } else if (rule->type == LXB_CSS_RULE_LIST) {
                process_rule_list(reinterpret_cast<lxb_css_rule_list_t *>(rule), origin, source);
            }
        }
    }

    void collect_inline_styles(lxb_dom_node_t *node) {
        if (node == nullptr) {
            return;
        }
        if (node->type == LXB_DOM_NODE_TYPE_ELEMENT) {
            std::size_t length = 0;
            const auto *value = lxb_dom_element_get_attribute(
                lxb_dom_interface_element(node), reinterpret_cast<const lxb_char_t *>("style"), 5, &length);
            if (value != nullptr && length > 0) {
                ensure_inline_parser();
                lxb_css_memory_clean(inline_memory);
                lxb_css_parser_clean(inline_parser);
                auto *list =
                    lxb_css_declaration_list_parse(inline_parser, reinterpret_cast<const lxb_char_t *>(value), length);
                if (list != nullptr) {
                    auto declarations = parse_declaration_list(list);
                    if (!declarations.empty()) {
                        inline_styles[node] = std::move(declarations);
                    }
                }
            }
        }
        for (lxb_dom_node_t *child = node->first_child; child != nullptr; child = child->next) {
            collect_inline_styles(child);
        }
    }
};

StyleResolver::StyleResolver(double base_font_size_px) : impl_(std::make_unique<Impl>(base_font_size_px)) {}

StyleResolver::~StyleResolver() = default;

void StyleResolver::add_stylesheet(std::string_view css, const std::string &source_name) {
    impl_->sheets.push_back(std::make_unique<CssSheet>(std::string(css), source_name));
}

void StyleResolver::set_ignored_properties(std::unordered_set<std::string> names) {
    impl_->ignored_properties = std::move(names);
}

void StyleResolver::prepare(const HtmlDoc &document) {
    prepare_impl(document, false);
}

void StyleResolver::prepare_reusing(const HtmlDoc &document) {
    prepare_impl(document, true);
}

void StyleResolver::prepare_impl(const HtmlDoc &document, bool reuse_rules) {
    impl_->matched.clear();
    impl_->inline_styles.clear();
    // Avoid the first few rehashes on ordinary documents. The maps keep their
    // buckets after clear(), so reuse across spine items is already cheap.
    impl_->matched.reserve(1024);
    impl_->inline_styles.reserve(64);
    if (!reuse_rules) {
        impl_->rule_declarations.clear();
        impl_->index.clear();
        impl_->order = 0;
    }
    impl_->ensure_selectors();

    const auto root = document.document_node();
    auto *root_node = static_cast<lxb_dom_node_t *>(root.raw());
    if (root_node == nullptr) {
        return;
    }
    if (!reuse_rules) {
        for (const auto &sheet : impl_->sheets) {
            auto *rules = reinterpret_cast<lxb_css_rule_list_t *>(sheet->root());
            impl_->process_rule_list(rules, 1, &sheet->text());
        }
    }
    impl_->match_tree(root_node);
    impl_->collect_inline_styles(root_node);

    // Inline declarations join the same cascade as author rules. They win ties
    // on origin, but a stylesheet `!important` still outranks a normal inline
    // declaration.
    for (const auto &[node, declarations] : impl_->inline_styles) {
        auto &target = impl_->matched[node];
        for (const auto &declaration : declarations) {
            MatchedDecl matched_decl;
            matched_decl.important = declaration.important;
            matched_decl.origin = 2;
            matched_decl.specificity = 0;
            matched_decl.order = impl_->order++;
            matched_decl.declaration = &declaration;
            target.push_back(matched_decl);
        }
    }

    for (auto &entry : impl_->matched) {
        sort_matched(entry.second);
    }
}

ComputedStyle StyleResolver::root_style() const {
    ComputedStyle style;
    style.font_size_px = impl_->base_font_size;
    return style;
}

ComputedStyle StyleResolver::compute(const HtmlDoc::Node &node, const ComputedStyle &parent) const {
    ComputedStyle style = parent;
    if (!node.is_element()) {
        return style;
    }

    const std::string_view tag = node.tag_view();
    const double parent_font_size = parent.font_size_px;
    apply_ua_defaults(tag, style, parent_font_size);
    if (node.has_attr("hidden")) {
        style.display = Display::None;
    }

    StyleState state;
    state.style = style;
    state.parent = &parent;
    state.ua_style = style;

    const CustomProperties *active_properties =
        parent.custom_properties != nullptr ? parent.custom_properties.get() : nullptr;
    std::shared_ptr<CustomProperties> custom_properties;

    const auto *raw = static_cast<const lxb_dom_node_t *>(node.raw());
    if (raw != nullptr) {
        const auto it = impl_->matched.find(raw);
        if (it != impl_->matched.end()) {
            // Custom properties take part in the cascade first. Their raw
            // values are kept so var() references can be resolved when a
            // supported property consumes them.
            for (const auto &matched : it->second) {
                if (matched.declaration == nullptr) {
                    continue;
                }
                const auto &declaration = *matched.declaration;
                if (!is_custom_property(declaration.name) || impl_->ignored_properties.count(declaration.name) != 0) {
                    continue;
                }
                if (custom_properties == nullptr) {
                    custom_properties = std::make_shared<CustomProperties>();
                    if (active_properties != nullptr) {
                        *custom_properties = *active_properties;
                    }
                }
                const std::string value = trim(declaration.raw_value);
                const std::string keyword = lower_ascii(value);
                if (keyword == "inherit" || keyword == "unset") {
                    bool inherited = false;
                    if (parent.custom_properties != nullptr) {
                        const auto parent_it = parent.custom_properties->find(declaration.name);
                        if (parent_it != parent.custom_properties->end()) {
                            (*custom_properties)[declaration.name] = parent_it->second;
                            inherited = true;
                        }
                    }
                    if (!inherited) {
                        custom_properties->erase(declaration.name);
                    }
                } else if (keyword == "initial" || keyword == "revert" || keyword == "revert-layer") {
                    custom_properties->erase(declaration.name);
                } else {
                    (*custom_properties)[declaration.name] = value;
                }
            }
            if (custom_properties != nullptr) {
                active_properties = custom_properties.get();
            }

            for (const auto &matched : it->second) {
                if (matched.declaration == nullptr) {
                    continue;
                }
                const auto &declaration = *matched.declaration;
                if (is_custom_property(declaration.name) || impl_->ignored_properties.count(declaration.name) != 0) {
                    continue;
                }
                if (declaration.property == Property::Unknown) {
                    // Unsupported properties were already ignored by
                    // apply_style_value(); skip the dispatch entirely.
                    continue;
                }
                StyleValue value = declaration.value;
                std::string raw_value = declaration.raw_value;
                if (declaration.has_var) {
                    const auto resolved = resolve_vars(raw_value, active_properties, 0);
                    if (!resolved.has_value()) {
                        // An unresolvable var() makes the declaration invalid
                        // at computed-value time.
                        continue;
                    }
                    raw_value = *resolved;
                    value = parse_value_text(raw_value);
                }
                apply_style_value(state, declaration.property, value, raw_value);
            }
        }
    }
    if (custom_properties != nullptr) {
        state.style.custom_properties = custom_properties;
    }

    // Resolve font size before margins, since em margins depend on it.
    if (state.font_size.has_value()) {
        const auto &value = *state.font_size;
        if (value.kind == ValueKind::Keyword) {
            double factor = 1.0;
            if (font_size_keyword(value.keyword, factor)) {
                state.style.font_size_px = parent_font_size * factor;
            }
        } else if (value.kind == ValueKind::Percentage) {
            state.style.font_size_px = parent_font_size * value.number / 100.0;
        } else if (value.kind == ValueKind::Length) {
            if (value.unit == LengthUnit::Em) {
                state.style.font_size_px = parent_font_size * value.number;
            } else if (value.unit == LengthUnit::Rem) {
                state.style.font_size_px = impl_->base_font_size * value.number;
            } else {
                state.style.font_size_px = length_to_px(Length{LengthKind::Length, value.number, value.unit},
                                                        parent_font_size, impl_->base_font_size);
            }
        } else if (value.kind == ValueKind::Number) {
            state.style.font_size_px = parent_font_size * value.number;
        }
    }

    if (state.margin_top.has_value()) {
        state.style.margin_top = Length{LengthKind::Length, 0.0, LengthUnit::Px};
        const auto &value = *state.margin_top;
        if (value.kind == ValueKind::Auto) {
            state.style.margin_top = Length{};
        } else if (value.kind == ValueKind::Length) {
            state.style.margin_top = Length{LengthKind::Length, value.number, value.unit};
        } else if (value.kind == ValueKind::Percentage) {
            state.style.margin_top = Length{LengthKind::Percentage, value.number, LengthUnit::Percent};
        } else if (value.kind == ValueKind::Number) {
            state.style.margin_top = Length{LengthKind::Number, value.number, LengthUnit::Px};
        }
    }
    if (state.margin_bottom.has_value()) {
        state.style.margin_bottom = Length{LengthKind::Length, 0.0, LengthUnit::Px};
        const auto &value = *state.margin_bottom;
        if (value.kind == ValueKind::Auto) {
            state.style.margin_bottom = Length{};
        } else if (value.kind == ValueKind::Length) {
            state.style.margin_bottom = Length{LengthKind::Length, value.number, value.unit};
        } else if (value.kind == ValueKind::Percentage) {
            state.style.margin_bottom = Length{LengthKind::Percentage, value.number, LengthUnit::Percent};
        } else if (value.kind == ValueKind::Number) {
            state.style.margin_bottom = Length{LengthKind::Number, value.number, LengthUnit::Px};
        }
    }

    // The margin shorthand is expanded into margin_top/margin_bottom by
    // apply_margin_value(), so no separate resolution is needed here.

    return state.style;
}

double Length::to_px(double font_size_px, double root_font_size_px) const {
    return length_to_px(*this, font_size_px, root_font_size_px);
}

} // namespace ce
