#include "ce/crc32.hpp"

#include <zlib-ng.h>

namespace ce {

std::uint32_t crc32(std::uint32_t crc, const void *data, std::size_t size) {
    if (data == nullptr) {
        return 0;
    }
    return zng_crc32_z(crc, static_cast<const std::uint8_t *>(data), size);
}

} // namespace ce
