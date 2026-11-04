#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace ce {

// Decode text using a BOM, an XML declaration, an HTML meta charset or a CSS
// @charset rule. Falls back to UTF-8 when nothing is declared.
[[nodiscard]] std::string decode_text(const std::vector<std::uint8_t> &data);

// Decode text with an explicit encoding name. An empty name means auto-detect.
// Unknown encodings throw ce::Error.
[[nodiscard]] std::string decode_text(const std::vector<std::uint8_t> &data, std::string_view encoding);

} // namespace ce
