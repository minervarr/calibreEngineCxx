#include "ce/zip.hpp"

#include <cstring>
#include <string_view>
#include <utility>

#include "ce/crc32.hpp"
#include "ce/error.hpp"
#include "core/deflate.hpp"

namespace ce {

namespace {

constexpr std::uint64_t MAX_ENTRY_SIZE = 256ull * 1024ull * 1024ull;

std::string last_error(const mz_zip_archive &archive) {
    const char *error = mz_zip_get_error_string(mz_zip_get_last_error(const_cast<mz_zip_archive *>(&archive)));
    return error != nullptr ? error : "unknown ZIP error";
}

// miniz's default locate is ASCII case-insensitive. Keep that behavior with
// the name index so manifest hrefs tolerate case differences.
std::string lower_ascii(std::string_view text) {
    std::string result;
    result.reserve(text.size());
    for (const char c : text) {
        result.push_back(c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c);
    }
    return result;
}

} // namespace

ZipReader::~ZipReader() {
    close();
}

ZipReader::ZipReader(ZipReader &&other) noexcept
    : archive_(other.archive_), index_(std::move(other.index_)), open_(other.open_) {
    other.open_ = false;
    std::memset(&other.archive_, 0, sizeof(other.archive_));
}

ZipReader &ZipReader::operator=(ZipReader &&other) noexcept {
    if (this != &other) {
        close();
        archive_ = other.archive_;
        index_ = std::move(other.index_);
        open_ = other.open_;
        other.open_ = false;
        std::memset(&other.archive_, 0, sizeof(other.archive_));
    }
    return *this;
}

void ZipReader::open(const std::string &path) {
    close();
    mz_zip_zero_struct(&archive_);
    if (!mz_zip_reader_init_file(&archive_, path.c_str(), 0)) {
        fail("Cannot open ZIP file '" + path + "': " + last_error(archive_));
    }
    open_ = true;

    const mz_uint count = mz_zip_reader_get_num_files(&archive_);
    index_.reserve(count);
    for (mz_uint i = 0; i < count; ++i) {
        const mz_uint needed = mz_zip_reader_get_filename(&archive_, i, nullptr, 0);
        if (needed <= 1) {
            continue;
        }
        std::string name(needed - 1, '\0');
        mz_zip_reader_get_filename(&archive_, i, name.data(), needed);
        index_.emplace(lower_ascii(name), i);
    }
}

void ZipReader::close() {
    if (open_) {
        mz_zip_reader_end(&archive_);
        open_ = false;
    }
    index_.clear();
}

int ZipReader::locate(const std::string &name) const {
    const auto it = index_.find(lower_ascii(name));
    if (it == index_.end()) {
        return -1;
    }
    return static_cast<int>(it->second);
}

bool ZipReader::has(const std::string &name) const {
    return locate(name) >= 0;
}

std::vector<std::uint8_t> ZipReader::read(const std::string &name) const {
    ZipEntryInfo info;
    std::vector<std::uint8_t> compressed = read_compressed(name, info);
    if (info.uncompressed_size == 0 && compressed.empty()) {
        return {};
    }
    if (info.method == 0) {
        if (static_cast<std::uint64_t>(compressed.size()) != info.uncompressed_size) {
            fail("ZIP entry '" + name + "' has an invalid uncompressed size");
        }
        if (crc32(0, compressed.data(), compressed.size()) != info.crc32) {
            fail("ZIP entry '" + name + "' failed CRC verification");
        }
        return compressed;
    }
    if (info.method != 8) {
        fail("ZIP entry '" + name + "' uses unsupported compression method " + std::to_string(info.method));
    }
    if (info.uncompressed_size > MAX_ENTRY_SIZE) {
        fail("ZIP entry '" + name + "' is too large to extract safely (" + std::to_string(info.uncompressed_size) +
             " bytes)");
    }

    std::vector<std::uint8_t> data(static_cast<std::size_t>(info.uncompressed_size));
    if (data.empty()) {
        RawInflateResult verified;
        try {
            verified = verify_raw(compressed.data(), compressed.size(), 0);
        } catch (const Error &error) {
            fail("Cannot read ZIP entry '" + name + "': " + error.what());
        }
        if (verified.size != 0 || verified.crc != info.crc32) {
            fail("ZIP entry '" + name + "' failed CRC verification");
        }
        return {};
    }
    try {
        inflate_raw(compressed.data(), compressed.size(), data.data(), data.size());
    } catch (const Error &error) {
        fail("Cannot read ZIP entry '" + name + "': " + error.what());
    }
    if (crc32(0, data.data(), data.size()) != info.crc32) {
        fail("ZIP entry '" + name + "' failed CRC verification");
    }
    return data;
}

std::vector<std::uint8_t> ZipReader::read_compressed(const std::string &name, ZipEntryInfo &info) const {
    const int index = locate(name);
    if (index < 0) {
        fail("ZIP entry not found: " + name);
    }
    mz_zip_archive_file_stat stat{};
    if (!mz_zip_reader_file_stat(const_cast<mz_zip_archive *>(&archive_), static_cast<mz_uint>(index), &stat)) {
        fail("Cannot stat ZIP entry '" + name + "': " + last_error(archive_));
    }
    if (stat.m_is_encrypted) {
        fail("ZIP entry '" + name + "' is encrypted");
    }
    if (stat.m_uncomp_size > MAX_ENTRY_SIZE || stat.m_comp_size > MAX_ENTRY_SIZE) {
        fail("ZIP entry '" + name + "' is too large to extract safely (" + std::to_string(stat.m_uncomp_size) +
             " bytes)");
    }
    if (stat.m_is_directory) {
        if (stat.m_uncomp_size != 0 || stat.m_comp_size != 0) {
            fail("ZIP entry '" + name + "' is a directory with a payload");
        }
        info.method = static_cast<std::uint16_t>(stat.m_method);
        info.crc32 = stat.m_crc32;
        info.compressed_size = stat.m_comp_size;
        info.uncompressed_size = stat.m_uncomp_size;
        return {};
    }
    if (stat.m_uncomp_size == 0 && stat.m_comp_size == 0) {
        info.method = static_cast<std::uint16_t>(stat.m_method);
        info.crc32 = stat.m_crc32;
        info.compressed_size = stat.m_comp_size;
        info.uncompressed_size = stat.m_uncomp_size;
        return {};
    }
    if (stat.m_comp_size == 0) {
        fail("ZIP entry '" + name + "' has no compressed payload");
    }
    if (stat.m_method != 0 && stat.m_method != 8) {
        fail("ZIP entry '" + name + "' uses unsupported compression method " + std::to_string(stat.m_method));
    }
    info.method = static_cast<std::uint16_t>(stat.m_method);
    info.crc32 = stat.m_crc32;
    info.compressed_size = stat.m_comp_size;
    info.uncompressed_size = stat.m_uncomp_size;

    std::vector<std::uint8_t> data(static_cast<std::size_t>(stat.m_comp_size));
    if (!data.empty() &&
        !mz_zip_reader_extract_to_mem(const_cast<mz_zip_archive *>(&archive_), static_cast<mz_uint>(index), data.data(),
                                      data.size(), MZ_ZIP_FLAG_COMPRESSED_DATA)) {
        fail("Cannot read ZIP entry '" + name + "': " + last_error(archive_));
    }
    return data;
}

std::vector<std::string> ZipReader::entries() const {
    std::vector<std::string> result;
    const mz_uint count = mz_zip_reader_get_num_files(const_cast<mz_zip_archive *>(&archive_));
    result.reserve(count);
    for (mz_uint i = 0; i < count; ++i) {
        char buffer[4096];
        const mz_uint length =
            mz_zip_reader_get_filename(const_cast<mz_zip_archive *>(&archive_), i, buffer, sizeof(buffer));
        if (length > 1) {
            result.emplace_back(buffer, length - 1);
        }
    }
    return result;
}

ZipWriter::~ZipWriter() {
    if (open_) {
        mz_zip_writer_end(&archive_);
    }
}

void ZipWriter::open(const std::string &path) {
    mz_zip_zero_struct(&archive_);
    if (!mz_zip_writer_init_file(&archive_, path.c_str(), 0)) {
        fail("Cannot create ZIP file '" + path + "': " + last_error(archive_));
    }
    open_ = true;
}

void ZipWriter::add(const std::string &name, const std::vector<std::uint8_t> &data, int level) {
    add_bytes(name, data.data(), data.size(), level);
}

void ZipWriter::add(const std::string &name, const std::string &data, int level) {
    add_bytes(name, data.data(), data.size(), level);
}

void ZipWriter::add_raw(const std::string &name, const std::vector<std::uint8_t> &data, std::uint16_t method,
                        std::uint32_t crc32, std::uint64_t uncompressed_size) {
    if (!open_) {
        fail("ZIP writer is not open");
    }
    if (method != 0 && method != 8) {
        fail("Cannot add '" + name + "' to ZIP: unsupported compression method " + std::to_string(method));
    }
    if (data.empty()) {
        if (uncompressed_size != 0) {
            fail("Cannot add '" + name + "' to ZIP: empty payload for a non-empty entry");
        }
        add_bytes(name, data.data(), data.size(), 0);
        return;
    }
    if (method == 0) {
        if (static_cast<std::uint64_t>(data.size()) != uncompressed_size) {
            fail("Cannot add '" + name + "' to ZIP: stored payload size mismatch");
        }
        add_bytes(name, data.data(), data.size(), 0);
        return;
    }
    if (deterministic_) {
        MZ_TIME_T fixed_time = static_cast<MZ_TIME_T>(315532800); // 1980-01-01 UTC
        if (!mz_zip_writer_add_mem_ex_v2(&archive_, name.c_str(), data.data(), data.size(), nullptr, 0,
                                         MZ_ZIP_FLAG_COMPRESSED_DATA, static_cast<mz_uint64>(uncompressed_size),
                                         static_cast<mz_uint32>(crc32), &fixed_time, nullptr, 0, nullptr, 0)) {
            fail("Cannot add '" + name + "' to ZIP: " + last_error(archive_));
        }
        return;
    }
    if (!mz_zip_writer_add_mem_ex_v2(&archive_, name.c_str(), data.data(), data.size(), nullptr, 0,
                                     MZ_ZIP_FLAG_COMPRESSED_DATA, static_cast<mz_uint64>(uncompressed_size),
                                     static_cast<mz_uint32>(crc32), nullptr, nullptr, 0, nullptr, 0)) {
        fail("Cannot add '" + name + "' to ZIP: " + last_error(archive_));
    }
}

void ZipWriter::add_bytes(const std::string &name, const void *data, std::size_t size, int level) {
    if (!open_) {
        fail("ZIP writer is not open");
    }

    // Small or explicitly stored payloads do not benefit from a compressor.
    // Everything else is compressed here with zlib-ng, then handed to miniz as
    // an already-compressed DEFLATE stream.
    if (size > 3 && level != 0) {
        const std::vector<std::uint8_t> compressed = deflate_raw(data, size, level);
        if (compressed.size() < size) {
            const std::uint32_t crc = crc32(0, data, size);
            if (deterministic_) {
                MZ_TIME_T fixed_time = static_cast<MZ_TIME_T>(315532800); // 1980-01-01 UTC
                if (!mz_zip_writer_add_mem_ex_v2(&archive_, name.c_str(), compressed.data(), compressed.size(), nullptr,
                                                 0, MZ_ZIP_FLAG_COMPRESSED_DATA, static_cast<mz_uint64>(size), crc,
                                                 &fixed_time, nullptr, 0, nullptr, 0)) {
                    fail("Cannot add '" + name + "' to ZIP: " + last_error(archive_));
                }
            } else if (!mz_zip_writer_add_mem_ex_v2(&archive_, name.c_str(), compressed.data(), compressed.size(),
                                                    nullptr, 0, MZ_ZIP_FLAG_COMPRESSED_DATA,
                                                    static_cast<mz_uint64>(size), crc, nullptr, nullptr, 0, nullptr,
                                                    0)) {
                fail("Cannot add '" + name + "' to ZIP: " + last_error(archive_));
            }
            return;
        }
    }

    if (deterministic_) {
        MZ_TIME_T fixed_time = static_cast<MZ_TIME_T>(315532800); // 1980-01-01 UTC
        if (!mz_zip_writer_add_mem_ex_v2(&archive_, name.c_str(), data, size, nullptr, 0, 0, 0, 0, &fixed_time, nullptr,
                                         0, nullptr, 0)) {
            fail("Cannot add '" + name + "' to ZIP: " + last_error(archive_));
        }
        return;
    }
    if (!mz_zip_writer_add_mem(&archive_, name.c_str(), data, size, 0)) {
        fail("Cannot add '" + name + "' to ZIP: " + last_error(archive_));
    }
}

void ZipWriter::close() {
    if (!open_) {
        return;
    }
    if (!mz_zip_writer_finalize_archive(&archive_)) {
        fail("Cannot finalize ZIP: " + last_error(archive_));
    }
    if (!mz_zip_writer_end(&archive_)) {
        fail("Cannot close ZIP: " + last_error(archive_));
    }
    open_ = false;
}

} // namespace ce
