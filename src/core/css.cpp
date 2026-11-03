#include "ce/css.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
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

struct StyleValue {
    ValueKind kind = ValueKind::Keyword;
    std::string keyword;
    double number = 0.0;
    LengthUnit unit = LengthUnit::Px;
};

struct StyleDecl {
    std::string name;
    StyleValue value;
    std::string raw_value;
    bool important = false;
};

struct MatchedDecl {
    bool important = false;
    int origin = 1;  // 0 = UA, 1 = author, 2 = inline
    std::uint32_t specificity = 0;
    std::size_t order = 0;
    std::vector<StyleDecl> declarations;
};

struct StyleState {
    ComputedStyle style;
    std::optional<StyleValue> font_size;
    std::optional<StyleValue> margin_top;
    std::optional<StyleValue> margin_bottom;
};

lxb_status_t append_string(const lxb_char_t* data, std::size_t length, void* ctx) {
    auto* out = static_cast<std::string*>(ctx);
    out->append(reinterpret_cast<const char*>(data), length);
    return LXB_STATUS_OK;
}

std::string serialize_rule(const lxb_css_rule_t* rule) {
    std::string out;
    lxb_css_rule_serialize(rule, append_string, &out);
    return out;
}

std::string serialize_declaration(const lxb_css_rule_declaration_t* declaration) {
    std::string out;
    lxb_css_rule_declaration_serialize(declaration, append_string, &out);
    return out;
}

std::string lower_ascii(std::string text) {
    for (auto& c : text) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return text;
}

bool starts_with_number(const std::string& text) {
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
    const auto lower = lower_ascii(text);

    if (lower == "auto") {
        return StyleValue{ValueKind::Auto, {}, 0.0, LengthUnit::Px};
    }
    if (lower == "none" || lower == "normal" || lower == "bold" || lower == "bolder" || lower == "lighter" ||
        lower == "italic" || lower == "oblique" || lower == "hidden" || lower == "collapse" ||
        lower == "visible" || lower == "pre" || lower == "pre-wrap" || lower == "pre-line" ||
        lower == "break-spaces" || lower == "nowrap" || lower == "block" || lower == "inline" ||
        lower == "inline-block" || lower == "inline-table" || lower == "inline-flex" ||
        lower == "inline-grid" || lower == "table" || lower == "table-row" || lower == "table-cell" ||
        lower == "table-row-group" || lower == "table-header-group" || lower == "table-footer-group" ||
        lower == "table-column" || lower == "table-column-group" || lower == "table-caption" ||
        lower == "flex" || lower == "grid" || lower == "list-item" || lower == "flow-root" ||
        lower == "contents" || lower == "ruby" || lower == "ruby-base" || lower == "ruby-text" ||
        lower == "xx-small" || lower == "x-small" || lower == "small" || lower == "medium" ||
        lower == "large" || lower == "x-large" || lower == "xx-large" || lower == "xxx-large" ||
        lower == "larger" || lower == "smaller") {
        return StyleValue{ValueKind::Keyword, lower, 0.0, LengthUnit::Px};
    }

    if (lower.size() > 1 && lower.back() == '%' && starts_with_number(lower)) {
        return StyleValue{ValueKind::Percentage, {}, std::strtod(lower.c_str(), nullptr), LengthUnit::Percent};
    }
    if (starts_with_number(lower)) {
        char* end = nullptr;
        const double number = std::strtod(lower.c_str(), &end);
        if (end != nullptr && *end != '\0') {
            const std::string unit = lower_ascii(std::string(end));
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

    return StyleValue{ValueKind::Keyword, lower, 0.0, LengthUnit::Px};
}

std::optional<StyleDecl> parse_declaration(const lxb_css_rule_declaration_t* declaration) {
    if (declaration == nullptr) {
        return std::nullopt;
    }
    std::string text = serialize_declaration(declaration);
    const auto colon = text.find(':');
    if (colon == std::string::npos) {
        return std::nullopt;
    }
    std::string name = lower_ascii(trim(text.substr(0, colon)));
    std::string value_text = trim(text.substr(colon + 1));
    const auto important_pos = lower_ascii(value_text).rfind("!important");
    if (important_pos != std::string::npos) {
        value_text = trim(value_text.substr(0, important_pos));
    }
    if (name.empty() || value_text.empty()) {
        return std::nullopt;
    }
    StyleDecl result;
    result.name = std::move(name);
    result.raw_value = value_text;
    result.value = parse_value_text(std::move(value_text));
    result.important = declaration->important;
    return result;
}

std::vector<StyleDecl> parse_declaration_list(lxb_css_rule_declaration_list_t* list) {
    std::vector<StyleDecl> result;
    if (list == nullptr) {
        return result;
    }
    for (lxb_css_rule_t* rule = list->first; rule != nullptr; rule = rule->next) {
        if (rule->type != LXB_CSS_RULE_DECLARATION) {
            continue;
        }
        if (auto declaration = parse_declaration(lxb_css_rule_declaration(rule))) {
            result.push_back(std::move(*declaration));
        }
    }
    return result;
}

void apply_style_value(StyleState& state, const std::string& name, const StyleValue& value, bool important);
void apply_declarations(StyleState& state, const std::vector<StyleDecl>& declarations);

double length_to_px(const Length& length, double font_size_px, double root_font_size_px);

double length_to_px(const Length& length, double font_size_px, double root_font_size_px) {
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

bool font_size_keyword(const std::string& keyword, double& factor) {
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

void apply_display(ComputedStyle& style, const StyleValue& value) {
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

void apply_margin_value(StyleState& state, const std::string& raw_value) {
    std::vector<std::string> parts;
    std::size_t start = 0;
    while (start < raw_value.size()) {
        while (start < raw_value.size() && std::isspace(static_cast<unsigned char>(raw_value[start])) != 0) {
            ++start;
        }
        std::size_t end = start;
        while (end < raw_value.size() && std::isspace(static_cast<unsigned char>(raw_value[end])) == 0) {
            ++end;
        }
        if (end > start) {
            parts.push_back(raw_value.substr(start, end - start));
        }
        start = end;
    }
    if (parts.empty()) {
        return;
    }
    std::vector<StyleValue> values;
    values.reserve(parts.size());
    for (const auto& part : parts) {
        values.push_back(parse_value_text(part));
    }
    auto top = values[0];
    auto bottom = values[0];
    if (values.size() == 2) {
        bottom = values[1];
    } else if (values.size() == 3) {
        bottom = values[2];
    } else if (values.size() >= 4) {
        bottom = values[2];
    }
    state.margin_top = top;
    state.margin_bottom = bottom;
}

void apply_style_value(StyleState& state, const std::string& name, const StyleValue& value,
                       const std::string& raw_value) {
    if (name == "display") {
        apply_display(state.style, value);
    } else if (name == "visibility") {
        if (value.kind == ValueKind::Keyword) {
            state.style.visibility =
                (value.keyword == "hidden" || value.keyword == "collapse") ? Visibility::Hidden : Visibility::Visible;
        }
    } else if (name == "font-style") {
        if (value.kind == ValueKind::Keyword) {
            state.style.font_style =
                (value.keyword == "italic" || value.keyword == "oblique") ? FontStyle::Italic : FontStyle::Normal;
        }
    } else if (name == "font-weight") {
        if (value.kind == ValueKind::Keyword) {
            if (value.keyword == "bold") {
                state.style.font_weight = 700;
            } else if (value.keyword == "normal") {
                state.style.font_weight = 400;
            } else if (value.keyword == "bolder") {
                state.style.font_weight = std::min(900, state.style.font_weight + 300);
            } else if (value.keyword == "lighter") {
                state.style.font_weight = std::max(100, state.style.font_weight - 300);
            }
        } else if (value.kind == ValueKind::Number) {
            state.style.font_weight = static_cast<int>(value.number);
        }
    } else if (name == "font-size") {
        state.font_size = value;
    } else if (name == "margin") {
        apply_margin_value(state, raw_value);
    } else if (name == "margin-top") {
        state.margin_top = value;
    } else if (name == "margin-bottom") {
        state.margin_bottom = value;
    } else if (name == "white-space") {
        if (value.kind == ValueKind::Keyword) {
            state.style.white_space =
                (value.keyword == "pre" || value.keyword == "pre-wrap" || value.keyword == "pre-line" ||
                 value.keyword == "break-spaces")
                    ? WhiteSpace::Pre
                    : WhiteSpace::Normal;
        }
    }
}

void apply_declarations(StyleState& state, const std::vector<StyleDecl>& declarations) {
    for (const auto& declaration : declarations) {
        apply_style_value(state, declaration.name, declaration.value, declaration.raw_value);
    }
}

void apply_ua_defaults(const std::string& tag, ComputedStyle& style, double parent_font_size) {
    style.display = Display::Inline;
    style.margin_top = Length{};
    style.margin_bottom = Length{};

    auto block = [&style]() { style.display = Display::Block; };
    auto font_size = [&style, parent_font_size](double factor) { style.font_size_px = parent_font_size * factor; };

    if (tag == "html" || tag == "body" || tag == "div" || tag == "p" || tag == "dl" || tag == "dt" ||
        tag == "dd" || tag == "blockquote" || tag == "figure" || tag == "figcaption" || tag == "section" ||
        tag == "article" || tag == "aside" || tag == "header" || tag == "footer" || tag == "nav" ||
        tag == "main" || tag == "address" || tag == "center" || tag == "form" || tag == "fieldset" ||
        tag == "legend" || tag == "ul" || tag == "ol" || tag == "li" || tag == "pre" || tag == "table" ||
        tag == "thead" || tag == "tbody" || tag == "tfoot" || tag == "tr" || tag == "td" || tag == "th" ||
        tag == "caption" || tag == "hr" || tag == "h1" || tag == "h2" || tag == "h3" || tag == "h4" ||
        tag == "h5" || tag == "h6") {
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
    }
}

bool media_allows(const std::string& prelude) {
    const auto lower = lower_ascii(prelude);
    if (lower.find("amzn-mobi") != std::string::npos) {
        return false;
    }
    if (lower.find("print") != std::string::npos && lower.find("screen") == std::string::npos &&
        lower.find("all") == std::string::npos) {
        return false;
    }
    if (lower.find("not screen") != std::string::npos) {
        return false;
    }
    return true;
}

class CssSheet {
  public:
    CssSheet(const std::string& css, const std::string& source) {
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
        if (lxb_css_stylesheet_parse(sheet_, parser_, reinterpret_cast<const lxb_char_t*>(css.data()), css.size()) !=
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

    CssSheet(const CssSheet&) = delete;
    CssSheet& operator=(const CssSheet&) = delete;

    [[nodiscard]] lxb_css_rule_t* root() const { return sheet_ != nullptr ? sheet_->root : nullptr; }

  private:
    lxb_css_parser_t* parser_ = nullptr;
    lxb_css_stylesheet_t* sheet_ = nullptr;
};

}  // namespace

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
    std::unordered_map<const lxb_dom_node_t*, std::vector<MatchedDecl>> matched;
    std::unordered_map<const lxb_dom_node_t*, std::vector<StyleDecl>> inline_styles;
    lxb_selectors_t* selectors = nullptr;
    lxb_css_parser_t* inline_parser = nullptr;
    lxb_css_memory_t* inline_memory = nullptr;
    std::size_t order = 0;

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
        Impl* impl = nullptr;
        const std::vector<StyleDecl>* declarations = nullptr;
        std::size_t order = 0;
    };

    static lxb_status_t match_callback(lxb_dom_node_t* node, lxb_css_selector_specificity_t specificity, void* ctx) {
        auto* context = static_cast<MatchContext*>(ctx);
        if (node == nullptr || context == nullptr) {
            return LXB_STATUS_OK;
        }
        MatchedDecl matched_decl;
        matched_decl.specificity = specificity;
        matched_decl.order = context->order;
        matched_decl.declarations = *context->declarations;
        context->impl->matched[node].push_back(std::move(matched_decl));
        return LXB_STATUS_OK;
    }

    void process_rule_list(lxb_css_rule_list_t* list, lxb_dom_node_t* root, int origin) {
        if (list == nullptr || root == nullptr) {
            return;
        }
        for (lxb_css_rule_t* rule = list->first; rule != nullptr; rule = rule->next) {
            if (rule->type == LXB_CSS_RULE_STYLE) {
                auto* style = lxb_css_rule_style(rule);
                auto declarations = parse_declaration_list(style->declarations);
                if (declarations.empty() || style->selector == nullptr) {
                    continue;
                }
                const std::size_t rule_order = order++;
                MatchContext context{this, &declarations, rule_order};
                lxb_selectors_find(selectors, root, style->selector, match_callback, &context);
            } else if (rule->type == LXB_CSS_RULE_AT_RULE) {
                auto* at = lxb_css_rule_at(rule);
                if (at->type == LXB_CSS_AT_RULE_MEDIA) {
                    const std::string text = serialize_rule(rule);
                    const auto brace = text.find('{');
                    const auto prelude = brace == std::string::npos ? text : text.substr(0, brace);
                    if (media_allows(prelude) && at->u.media != nullptr) {
                        process_rule_list(at->u.media->block, root, origin);
                    }
                }
            } else if (rule->type == LXB_CSS_RULE_LIST) {
                process_rule_list(reinterpret_cast<lxb_css_rule_list_t*>(rule), root, origin);
            }
        }
    }

    void collect_inline_styles(lxb_dom_node_t* node) {
        if (node == nullptr) {
            return;
        }
        if (node->type == LXB_DOM_NODE_TYPE_ELEMENT) {
            std::size_t length = 0;
            const auto* value = lxb_dom_element_get_attribute(lxb_dom_interface_element(node),
                                                              reinterpret_cast<const lxb_char_t*>("style"), 5, &length);
            if (value != nullptr && length > 0) {
                ensure_inline_parser();
                lxb_css_memory_clean(inline_memory);
                lxb_css_parser_clean(inline_parser);
                auto* list = lxb_css_declaration_list_parse(
                    inline_parser, reinterpret_cast<const lxb_char_t*>(value), length);
                if (list != nullptr) {
                    auto declarations = parse_declaration_list(list);
                    if (!declarations.empty()) {
                        inline_styles[node] = std::move(declarations);
                    }
                }
            }
        }
        for (lxb_dom_node_t* child = node->first_child; child != nullptr; child = child->next) {
            collect_inline_styles(child);
        }
    }
};

StyleResolver::StyleResolver(double base_font_size_px) : impl_(std::make_unique<Impl>(base_font_size_px)) {}

StyleResolver::~StyleResolver() = default;

void StyleResolver::add_stylesheet(std::string_view css, const std::string& source_name) {
    impl_->sheets.push_back(std::make_unique<CssSheet>(std::string(css), source_name));
}

void StyleResolver::prepare(const HtmlDoc& document) {
    impl_->matched.clear();
    impl_->inline_styles.clear();
    impl_->order = 0;
    impl_->ensure_selectors();

    const auto root = document.document_node();
    auto* root_node = static_cast<lxb_dom_node_t*>(root.raw());
    if (root_node == nullptr) {
        return;
    }
    for (const auto& sheet : impl_->sheets) {
        auto* rules = reinterpret_cast<lxb_css_rule_list_t*>(sheet->root());
        impl_->process_rule_list(rules, root_node, 1);
    }
    impl_->collect_inline_styles(root_node);

    for (auto& entry : impl_->matched) {
        std::stable_sort(entry.second.begin(), entry.second.end(), [](const MatchedDecl& a, const MatchedDecl& b) {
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
        });
    }
}

ComputedStyle StyleResolver::root_style() const {
    ComputedStyle style;
    style.font_size_px = impl_->base_font_size;
    return style;
}

ComputedStyle StyleResolver::compute(const HtmlDoc::Node& node, const ComputedStyle& parent) const {
    ComputedStyle style = parent;
    if (!node.is_element()) {
        return style;
    }

    const std::string tag = node.tag();
    const double parent_font_size = parent.font_size_px;
    apply_ua_defaults(tag, style, parent_font_size);

    StyleState state;
    state.style = style;

    const auto* raw = static_cast<const lxb_dom_node_t*>(node.raw());
    if (raw != nullptr) {
        const auto it = impl_->matched.find(raw);
        if (it != impl_->matched.end()) {
            for (const auto& matched : it->second) {
                apply_declarations(state, matched.declarations);
            }
        }
        const auto inline_it = impl_->inline_styles.find(raw);
        if (inline_it != impl_->inline_styles.end()) {
            apply_declarations(state, inline_it->second);
        }
    }

    // Resolve font size before margins, since em margins depend on it.
    if (state.font_size.has_value()) {
        const auto& value = *state.font_size;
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
                state.style.font_size_px =
                    length_to_px(Length{LengthKind::Length, value.number, value.unit}, parent_font_size,
                                 impl_->base_font_size);
            }
        } else if (value.kind == ValueKind::Number) {
            state.style.font_size_px = parent_font_size * value.number;
        }
    }

    if (state.margin_top.has_value()) {
        state.style.margin_top = Length{LengthKind::Length, 0.0, LengthUnit::Px};
        const auto& value = *state.margin_top;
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
        const auto& value = *state.margin_bottom;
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

}  // namespace ce
