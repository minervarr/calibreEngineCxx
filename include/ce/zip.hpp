#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <miniz.h>

namespace ce {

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
    [[nodiscard]] std::vector<std::string> entries() const;

  private:
    void close();

    mz_zip_archive archive_{};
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
    void add(const std::string &name, const std::vector<std::uint8_t> &data);
    void add(const std::string &name, const std::string &data);
    void close();

  private:
    void add_bytes(const std::string &name, const void *data, std::size_t size);

    mz_zip_archive archive_{};
    bool open_ = false;
    bool deterministic_ = false;
};

} // namespace ce
