#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace ce {

// Raw DEFLATE (no zlib/gzip wrapper) used for ZIP method 8 payloads.
// All functions throw ce::Error with an actionable message on malformed input.
[[nodiscard]] std::vector<std::uint8_t> deflate_raw(const void *data, std::size_t size, int level);

// Decompresses into an exactly sized buffer. Throws when the stream is
// truncated, invalid, or produces more than out_size bytes.
void inflate_raw(const std::uint8_t *data, std::size_t size, std::uint8_t *out, std::size_t out_size);

struct RawInflateResult {
    std::uint64_t size = 0;
    std::uint32_t crc = 0;
};

// Streams the payload through a fixed buffer, computing size and CRC without
// retaining the decompressed image. Aborts as soon as max_output is exceeded.
[[nodiscard]] RawInflateResult verify_raw(const std::uint8_t *data, std::size_t size, std::uint64_t max_output);

} // namespace ce
