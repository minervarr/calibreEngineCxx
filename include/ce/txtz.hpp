#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "ce/epub.hpp"

namespace ce {

struct OutputImage {
    std::string href;                   // manifest href, for callers that need to identify the cover
    std::string name;                   // archive-internal name, e.g. images/000000.jpg
    const ManifestItem *item = nullptr; // non-owning; the Book must outlive the writer
};

struct TxtzOptions {
    std::string text_name = "index.txt";
    bool deterministic = false;
    std::string newline = "system";
    std::string encoding = "utf-8";
};

void write_txtz(const std::string &path, const std::string &text, const std::vector<OutputImage> &images,
                const std::string &metadata_opf, const TxtzOptions &options);

void write_text_file(const std::string &path, const std::string &text, const std::string &encoding,
                     const std::string &newline);

void write_markdown_bundle(const std::string &path, const std::string &text, const std::vector<OutputImage> &images,
                           const std::string &image_dir, const std::string &newline = "system");

[[nodiscard]] std::string build_metadata_opf(const Book &book, const std::string &formatting,
                                             const std::string &cover_relpath);

} // namespace ce
