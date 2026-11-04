#pragma once

#include <cstddef>
#include <cstdint>

namespace ce {

// Standard CRC-32 (IEEE 802.3, as used by ZIP). Pass 0 as the initial value
// for a fresh checksum. Backed by zlib-ng's runtime-dispatched implementation
// (PCLMUL/AVX on x86, hardware CRC on ARM).
[[nodiscard]] std::uint32_t crc32(std::uint32_t crc, const void *data, std::size_t size);

} // namespace ce
