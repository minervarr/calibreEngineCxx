#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "ce/encoding.hpp"
#include "ce/log.hpp"

namespace ce {

class ZipReader;

struct Author {
    std::string name;
    std::string file_as;
    std::string role;
};

struct Identifier {
    std::string id;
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
    // OPF package/@unique-identifier: the id of the primary identifier.
    std::string unique_identifier;
    std::string series;
    std::optional<double> series_index;
    std::vector<std::string> subjects;
    std::string cover_id;
    // OPF rendition:layout=pre-paginated. Used as the primary fixed-layout
    // signal; geometry detection remains a conservative fallback.
    bool pre_paginated = false;
};

struct ManifestItem {
    std::string id;
    std::string href;
    std::string archive_path;
    std::string media_type;
    std::string properties;
    std::string encoding;
    std::vector<std::uint8_t> data;
    // Images keep their ZIP payload compressed until an output writer needs
    // the bytes. method 8 is a raw DEFLATE stream; method 0 is stored data.
    std::vector<std::uint8_t> compressed_data;
    std::uint16_t compression_method = 0;
    std::uint32_t crc32_value = 0;
    std::uint64_t uncompressed_size = 0;

    [[nodiscard]] bool has_property(std::string_view name) const;
    [[nodiscard]] const std::string &text() const;
    // Inflates a compressed image and verifies its size and CRC. Throws
    // ce::Error on corrupt data or an unsupported compression method.
    [[nodiscard]] std::vector<std::uint8_t> decoded_bytes() const;
    // Verifies the payload without retaining the decompressed bytes.
    void verify() const;

    // Implementation detail for text(): decoded form of data, computed once.
    mutable std::string decoded_text_;
    mutable bool text_decoded_ = false;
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
    std::string input_encoding;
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
    void build_manifest_indexes() const;

    mutable std::unordered_map<std::string, std::size_t> manifest_by_id_;
    mutable std::unordered_map<std::string, std::size_t> manifest_by_archive_;
    mutable bool manifest_indexes_built_ = false;
};

struct EpubReadOptions {
    // Raw image payloads are only useful when the output writes images.
    bool load_images = true;
    // Fonts, search indexes and other non-rendered resources are skipped
    // unless the debug pipeline needs a complete dump.
    bool load_auxiliary = false;
};

class EpubReader {
  public:
    static Book read(const std::string &path, const Log &log, std::string_view input_encoding = {},
                     const EpubReadOptions &options = {});

  private:
    static void read_opf(Book &book, const std::vector<std::uint8_t> &opf_data, const Log &log,
                         std::string_view input_encoding);
    static void load_manifest_data(Book &book, ZipReader &zip, const Log &log, const EpubReadOptions &options);
};

[[nodiscard]] bool is_html_media_type(std::string_view media_type);
[[nodiscard]] bool is_css_media_type(std::string_view media_type);
[[nodiscard]] bool is_image_media_type(std::string_view media_type);

} // namespace ce
