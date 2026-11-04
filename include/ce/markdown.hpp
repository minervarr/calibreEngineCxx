#pragma once

#include <string>
#include <vector>

#include "ce/epub.hpp"
#include "ce/log.hpp"
#include "ce/txtz.hpp"

namespace ce {

struct MarkdownOptions {
    bool keep_images = false;
    bool keep_links = false;
    bool use_alt_text_for_images = false;
    bool gfm = true;
    bool front_matter = false;
    bool inline_toc = false;
    bool fenced_code = true;
    bool tables = true;
    int max_line_length = 0;
    bool force_max_line_length = false;
    std::string image_prefix = "images";
    std::string extra_css;
    std::vector<std::string> filter_css;
    double base_font_size_px = 16.0;
    // When non-empty, the computed style of every element is written to this
    // TSV file, one row per element. Used by --debug-pipeline.
    std::string debug_styles_path;
};

struct RenderedText {
    std::string text;
    std::vector<std::string> used_images; // manifest hrefs, sorted by href
};

[[nodiscard]] std::vector<OutputImage> collect_images(const Book &book, const std::vector<std::string> &used_hrefs,
                                                      const std::string &prefix);

class MarkdownRenderer {
  public:
    static RenderedText render(const Book &book, const MarkdownOptions &options, const Log &log);
};

class PlainTextRenderer {
  public:
    static RenderedText render(const Book &book, const MarkdownOptions &options, const Log &log);
};

} // namespace ce
