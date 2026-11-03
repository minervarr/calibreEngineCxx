#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "ce/css.hpp"
#include "ce/html.hpp"

TEST_CASE("resolves selectors, inheritance and inline styles") {
    ce::HtmlDoc document;
    document.parse("<html><body><h1 class='title'>Title</h1><p class='bold'>Text</p>"
                   "<span style='font-weight: bold'>Inline</span></body></html>");

    ce::StyleResolver resolver(16.0);
    resolver.add_stylesheet(".title { font-size: 2em; margin-top: 2em; } .bold { font-weight: bold; } "
                            "body { font-size: 10pt; }",
                            "test.css");
    resolver.prepare(document);

    const auto body_node = document.body();
    const auto body = resolver.compute(body_node, resolver.root_style());
    REQUIRE(body.display == ce::Display::Block);
    REQUIRE(body.font_size_px == Catch::Approx(13.333).margin(0.01));

    const auto title_node = body_node.find_first("h1");
    const auto title = resolver.compute(title_node, body);
    REQUIRE(title.font_size_px == Catch::Approx(26.666).margin(0.01));
    REQUIRE(title.margin_top.to_px(title.font_size_px, 16.0) == Catch::Approx(53.333).margin(0.01));

    const auto paragraph_node = body_node.find_first("p");
    const auto paragraph = resolver.compute(paragraph_node, body);
    REQUIRE(paragraph.font_weight == 700);
    REQUIRE(paragraph.margin_top.to_px(paragraph.font_size_px, 16.0) == Catch::Approx(13.333).margin(0.01));

    const auto span_node = body_node.find_first("span");
    const auto span = resolver.compute(span_node, body);
    REQUIRE(span.font_weight == 700);
}
