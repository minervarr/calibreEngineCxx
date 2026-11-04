#include "core/deflate.hpp"

#include <zlib-ng.h>

#include <array>
#include <limits>
#include <string>

#include "ce/error.hpp"

namespace ce {

namespace {

constexpr int RAW_WINDOW_BITS = -15; // raw DEFLATE, no zlib wrapper
constexpr std::size_t VERIFY_BUFFER_SIZE = 64 * 1024;

std::string zlib_error(const zng_stream &stream, const char *fallback) {
    return stream.msg != nullptr ? std::string(stream.msg) : std::string(fallback);
}

struct InflateGuard {
    zng_stream stream{};
    bool open = false;

    ~InflateGuard() {
        if (open) {
            zng_inflateEnd(&stream);
        }
    }
};

struct DeflateGuard {
    zng_stream stream{};
    bool open = false;

    ~DeflateGuard() {
        if (open) {
            zng_deflateEnd(&stream);
        }
    }
};

} // namespace

std::vector<std::uint8_t> deflate_raw(const void *data, std::size_t size, int level) {
    if (size > std::numeric_limits<std::uint32_t>::max()) {
        fail("DEFLATE input is too large");
    }

    DeflateGuard guard;
    if (zng_deflateInit2(&guard.stream, level, Z_DEFLATED, RAW_WINDOW_BITS, 8, Z_DEFAULT_STRATEGY) != Z_OK) {
        fail("Cannot initialize the DEFLATE compressor");
    }
    guard.open = true;

    const auto bound = zng_deflateBound(&guard.stream, static_cast<unsigned long>(size));
    if (bound > std::numeric_limits<std::uint32_t>::max()) {
        fail("DEFLATE output is too large");
    }
    std::vector<std::uint8_t> out(static_cast<std::size_t>(bound));

    guard.stream.next_in = static_cast<const std::uint8_t *>(data);
    guard.stream.avail_in = static_cast<std::uint32_t>(size);
    guard.stream.next_out = out.data();
    guard.stream.avail_out = static_cast<std::uint32_t>(out.size());

    if (zng_deflate(&guard.stream, Z_FINISH) != Z_STREAM_END) {
        fail("Cannot compress DEFLATE payload: " + zlib_error(guard.stream, "invalid stream state"));
    }
    out.resize(static_cast<std::size_t>(guard.stream.total_out));
    return out;
}

void inflate_raw(const std::uint8_t *data, std::size_t size, std::uint8_t *out, std::size_t out_size) {
    if (size > std::numeric_limits<std::uint32_t>::max() || out_size > std::numeric_limits<std::uint32_t>::max()) {
        fail("DEFLATE payload is too large");
    }

    InflateGuard guard;
    if (zng_inflateInit2(&guard.stream, RAW_WINDOW_BITS) != Z_OK) {
        fail("Cannot initialize the DEFLATE decompressor");
    }
    guard.open = true;

    guard.stream.next_in = data;
    guard.stream.avail_in = static_cast<std::uint32_t>(size);
    guard.stream.next_out = out;
    guard.stream.avail_out = static_cast<std::uint32_t>(out_size);

    const int status = zng_inflate(&guard.stream, Z_FINISH);
    if (status != Z_STREAM_END) {
        fail("Invalid DEFLATE stream: " + zlib_error(guard.stream, "unexpected end of data"));
    }
    if (guard.stream.total_out != out_size) {
        fail("Invalid DEFLATE stream: uncompressed size mismatch");
    }
}

RawInflateResult verify_raw(const std::uint8_t *data, std::size_t size, std::uint64_t max_output) {
    if (size > std::numeric_limits<std::uint32_t>::max()) {
        fail("DEFLATE payload is too large");
    }

    InflateGuard guard;
    if (zng_inflateInit2(&guard.stream, RAW_WINDOW_BITS) != Z_OK) {
        fail("Cannot initialize the DEFLATE decompressor");
    }
    guard.open = true;

    guard.stream.next_in = data;
    guard.stream.avail_in = static_cast<std::uint32_t>(size);

    std::array<std::uint8_t, VERIFY_BUFFER_SIZE> buffer{};
    RawInflateResult result;
    int status = Z_OK;
    while (status != Z_STREAM_END) {
        guard.stream.next_out = buffer.data();
        guard.stream.avail_out = static_cast<std::uint32_t>(buffer.size());
        status = zng_inflate(&guard.stream, Z_NO_FLUSH);
        const std::size_t produced = buffer.size() - guard.stream.avail_out;
        result.size += produced;
        if (result.size > max_output) {
            fail("Invalid DEFLATE stream: uncompressed data exceeds the declared size");
        }
        if (produced != 0) {
            result.crc = zng_crc32_z(result.crc, buffer.data(), produced);
        }
        if (status == Z_STREAM_END) {
            break;
        }
        if (status != Z_OK && status != Z_BUF_ERROR) {
            fail("Invalid DEFLATE stream: " + zlib_error(guard.stream, "corrupt data"));
        }
        if (produced == 0 && guard.stream.avail_in == 0) {
            fail("Invalid DEFLATE stream: unexpected end of data");
        }
    }
    return result;
}

} // namespace ce
