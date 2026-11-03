#pragma once

#include <memory>
#include <string>
#include <string_view>

#include "ce/html.hpp"

namespace ce {

enum class Display : unsigned char { Inline, Block, None };
enum class Visibility : unsigned char { Visible, Hidden };
enum class FontStyle : unsigned char { Normal, Italic };
enum class WhiteSpace : unsigned char { Normal, Pre };

enum class LengthKind : unsigned char { Auto, Length, Percentage, Number };
enum class LengthUnit : unsigned char { Px, Pt, Pc, In, Cm, Mm, Em, Rem, Ex, Ch, Percent, Other };

struct Length {
    LengthKind kind = LengthKind::Auto;
    double value = 0.0;
    LengthUnit unit = LengthUnit::Px;

    [[nodiscard]] double to_px(double font_size_px, double root_font_size_px) const;
};

struct ComputedStyle {
    Display display = Display::Inline;
    Visibility visibility = Visibility::Visible;
    FontStyle font_style = FontStyle::Normal;
    int font_weight = 400;
    double font_size_px = 16.0;
    Length margin_top{};
    Length margin_bottom{};
    WhiteSpace white_space = WhiteSpace::Normal;

    [[nodiscard]] bool bold() const {
        return font_weight >= 600;
    }
    [[nodiscard]] bool italic() const {
        return font_style == FontStyle::Italic;
    }
};

class StyleResolver {
  public:
    explicit StyleResolver(double base_font_size_px = 16.0);
    ~StyleResolver();
    StyleResolver(const StyleResolver &) = delete;
    StyleResolver &operator=(const StyleResolver &) = delete;

    void add_stylesheet(std::string_view css, const std::string &source_name);
    void prepare(const HtmlDoc &document);

    [[nodiscard]] ComputedStyle root_style() const;
    [[nodiscard]] ComputedStyle compute(const HtmlDoc::Node &node, const ComputedStyle &parent) const;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace ce
