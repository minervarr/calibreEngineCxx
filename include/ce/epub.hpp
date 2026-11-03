#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "ce/log.hpp"

namespace ce {

struct Author {
    std::string name;
    std::string file_as;
    std::string role;
};

struct Identifier {
    std::string scheme;
    std::string value;
};

struct Metadata {
    std::string title;
    std::string title_sort;
    std::vector<Author> authors;
    std::string language;
    std::string publisher;
    std::string pubdate;
    std::string description;
    std::vector<Identifier> identifiers;
    std::string series;
    std::optional<double> series_index;
    std::vector<std::string> subjects;
    std::string cover_id;
};

struct ManifestItem {
    std::string id;
    std::string href;
    std::string media_type;
    std::string properties;
    std::vector<std::uint8_t> data;

    [[nodiscard]] bool has_property(std::string_view name) const;
    [[nodiscard]] std::string text() const;
};

struct SpineItem {
    std::string idref;
    bool linear = true;
    std::size_t manifest_index = 0;
};

struct TocEntry {
    std::string title;
    std::string href;
    std::vector<TocEntry> children;
};

struct Book {
    std::string source_path;
    std::string opf_path;
    std::string opf_dir;
    Metadata metadata;
    std::vector<ManifestItem> manifest;
    std::vector<SpineItem> spine;
    std::vector<TocEntry> toc;
    std::string cover_href_;
    std::string toc_id_;

    [[nodiscard]] const ManifestItem *manifest_by_id(std::string_view id) const;
    [[nodiscard]] const ManifestItem *manifest_by_href(std::string_view href) const;
    [[nodiscard]] std::size_t manifest_index_by_href(std::string_view href) const;
    [[nodiscard]] std::string cover_href() const;

  private:
    friend class EpubReader;
};

class EpubReader {
  public:
    static Book read(const std::string &path, const Log &log);

  private:
    static void read_opf(Book &book, const std::vector<std::uint8_t> &opf_data, const Log &log);
    static void load_manifest_data(Book &book, const std::string &epub_path, const Log &log);
};

[[nodiscard]] std::string decode_text(const std::vector<std::uint8_t> &data);
[[nodiscard]] bool is_html_media_type(std::string_view media_type);
[[nodiscard]] bool is_css_media_type(std::string_view media_type);
[[nodiscard]] bool is_image_media_type(std::string_view media_type);

} // namespace ce
