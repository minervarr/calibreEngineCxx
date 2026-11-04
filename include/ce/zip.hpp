#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include <miniz.h>

namespace ce {

struct ZipEntryInfo {
    std::uint16_t method = 0;
    std::uint32_t crc32 = 0;
    std::uint64_t compressed_size = 0;
    std::uint64_t uncompressed_size = 0;
};

class ZipReader {
  public:
    ZipReader() = default;
    ~ZipReader();
    ZipReader(const ZipReader &) = delete;
    ZipReader &operator=(const ZipReader &) = delete;
    ZipReader(ZipReader &&other) noexcept;
    ZipReader &operator=(ZipReader &&other) noexcept;

    void open(const std::string &path);
    [[nodiscard]] bool has(const std::string &name) const;
    [[nodiscard]] std::vector<std::uint8_t> read(const std::string &name) const;
    // Reads the raw ZIP payload: the DEFLATE stream for method 8, or the
    // stored bytes for method 0. No inflate and no CRC verification.
    [[nodiscard]] std::vector<std::uint8_t> read_compressed(const std::string &name, ZipEntryInfo &info) const;
    [[nodiscard]] std::vector<std::string> entries() const;

  private:
    void close();
    [[nodiscard]] int locate(const std::string &name) const;

    mz_zip_archive archive_{};
    std::unordered_map<std::string, mz_uint> index_;
    bool open_ = false;
};

class ZipWriter {
  public:
    ZipWriter() = default;
    ~ZipWriter();
    ZipWriter(const ZipWriter &) = delete;
    ZipWriter &operator=(const ZipWriter &) = delete;

    void open(const std::string &path);
    void set_deterministic(bool value) {
        deterministic_ = value;
    }
    void add(const std::string &name, const std::vector<std::uint8_t> &data, int level = MZ_DEFAULT_COMPRESSION);
    void add(const std::string &name, const std::string &data, int level = MZ_DEFAULT_COMPRESSION);
    // Adds an already-compressed payload without recompressing it.
    // method 8 copies the DEFLATE stream; method 0 stores the bytes.
    void add_raw(const std::string &name, const std::vector<std::uint8_t> &data, std::uint16_t method,
                 std::uint32_t crc32, std::uint64_t uncompressed_size);
    void close();

  private:
    void add_bytes(const std::string &name, const void *data, std::size_t size, int level);

    mz_zip_archive archive_{};
    bool open_ = false;
    bool deterministic_ = false;
};

} // namespace ce
