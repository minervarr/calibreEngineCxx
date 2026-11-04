#pragma once

#include <string>

namespace ce {

// EPUB-internal paths always use forward slashes, are relative to the OPF
// directory and have no leading slash.
[[nodiscard]] std::string path_dirname(const std::string &path);
[[nodiscard]] std::string path_basename(const std::string &path);
[[nodiscard]] std::string path_join(const std::string &base, const std::string &child);
[[nodiscard]] std::string normalize_path(const std::string &path);
// Normalize a document-relative href without dropping leading ".." segments.
[[nodiscard]] std::string normalize_href_path(const std::string &path);
[[nodiscard]] std::string percent_decode(const std::string &text);
[[nodiscard]] std::string percent_encode_path(const std::string &text);
[[nodiscard]] std::string resolve_href(const std::string &document_path, const std::string &href);
[[nodiscard]] std::string strip_fragment(const std::string &href, std::string &fragment);
[[nodiscard]] bool is_external_url(const std::string &href);

} // namespace ce
