#pragma once

#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

#include "ce/html.hpp"

namespace ce {

enum class Display : unsigned char { Inline, Block, None };
enum class Visibility : unsigned char { Visible, Hidden };
enum class FontStyle : unsigned char { Normal, Italic };
enum class WhiteSpace : unsigned char { Normal, Pre, PreWrap, PreLine, BreakSpaces, Nowrap };
enum class TextTransform : unsigned char { None, Uppercase, Lowercase, Capitalize };
enum class ListStyle : unsigned char { Disc, Circle, Square, None, Decimal, Other };
enum class VerticalAlign : unsigned char { Baseline, Super, Sub };
enum class Position : unsigned char { Static, Relative, Absolute, Fixed };
enum class TextAlign : unsigned char { Start, Center, End, Justify };

enum FontFamilyFlag : unsigned char {
    FamilySerif = 1U << 0U,
    FamilySans = 1U << 1U,
    FamilyMono = 1U << 2U,
};

enum class LengthKind : unsigned char { Auto, Length, Percentage, Number };
enum class LengthUnit : unsigned char { Px, Pt, Pc, In, Cm, Mm, Em, Rem, Ex, Ch, Percent, Other };

struct Length {
    LengthKind kind = LengthKind::Auto;
    double value = 0.0;
    LengthUnit unit = LengthUnit::Px;

    [[nodiscard]] double to_px(double font_size_px, double root_font_size_px) const;
};

// Evaluates a CSS media query list against the medium used for text
// extraction. A comma-separated list matches when any query matches, `not`
// negates a single query, and unknown media features are treated as matching
// so that styles are not dropped on incomplete information.
[[nodiscard]] bool media_query_allows(std::string_view query, std::string_view target = "screen");

// Custom property values are kept as raw text and resolved when a supported
// property references them with var(). The map is shared copy-on-write so
// computed styles stay cheap to copy and do not allocate unless a stylesheet
// defines custom properties.
using CustomProperties = std::unordered_map<std::string, std::string>;

struct ComputedStyle {
    Display display = Display::Inline;
    Visibility visibility = Visibility::Visible;
    FontStyle font_style = FontStyle::Normal;
    int font_weight = 400;
    double font_size_px = 16.0;
    Length margin_top{};
    Length margin_bottom{};
    WhiteSpace white_space = WhiteSpace::Normal;
    TextTransform text_transform = TextTransform::None;
    ListStyle list_style = ListStyle::Disc;
    VerticalAlign vertical_align = VerticalAlign::Baseline;
    Position position = Position::Static;
    TextAlign text_align = TextAlign::Start;
    Length left{};
    Length right{};
    Length top{};
    Length bottom{};
    Length width{};
    Length height{};
    Length line_height{};
    Length text_indent{LengthKind::Length, 0.0, LengthUnit::Px};
    std::uint32_t font_family_id = 0;
    unsigned char font_family_flags = 0;
    int family_weight_hint = 0;
    bool family_italic_hint = false;
    bool line_through = false;
    std::shared_ptr<const CustomProperties> custom_properties;

    [[nodiscard]] int effective_weight() const {
        return std::max(font_weight, family_weight_hint);
    }
    [[nodiscard]] bool bold() const {
        return effective_weight() >= 600;
    }
    [[nodiscard]] bool italic() const {
        return font_style == FontStyle::Italic || family_italic_hint;
    }
};

class StyleResolver {
  public:
    explicit StyleResolver(double base_font_size_px = 16.0);
    ~StyleResolver();
    StyleResolver(const StyleResolver &) = delete;
    StyleResolver &operator=(const StyleResolver &) = delete;

    void add_stylesheet(std::string_view css, const std::string &source_name);
    void set_ignored_properties(std::unordered_set<std::string> names);
    void prepare(const HtmlDoc &document);
    // Re-match a document against the already parsed stylesheets. The caller
    // must ensure the stylesheet sequence is identical to the last prepare().
    void prepare_reusing(const HtmlDoc &document);

    [[nodiscard]] ComputedStyle root_style() const;
    [[nodiscard]] ComputedStyle compute(const HtmlDoc::Node &node, const ComputedStyle &parent) const;

  private:
    void prepare_impl(const HtmlDoc &document, bool reuse_rules);

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace ce
