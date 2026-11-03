#include "ce/zip.hpp"

#include <cstring>
#include <utility>

#include "ce/error.hpp"

namespace ce {

namespace {

std::string last_error(const mz_zip_archive &archive) {
    const char *error = mz_zip_get_error_string(mz_zip_get_last_error(const_cast<mz_zip_archive *>(&archive)));
    return error != nullptr ? error : "unknown ZIP error";
}

} // namespace

ZipReader::~ZipReader() {
    close();
}

ZipReader::ZipReader(ZipReader &&other) noexcept : archive_(other.archive_), open_(other.open_) {
    other.open_ = false;
    std::memset(&other.archive_, 0, sizeof(other.archive_));
}

ZipReader &ZipReader::operator=(ZipReader &&other) noexcept {
    if (this != &other) {
        close();
        archive_ = other.archive_;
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
}

void ZipReader::close() {
    if (open_) {
        mz_zip_reader_end(&archive_);
        open_ = false;
    }
}

bool ZipReader::has(const std::string &name) const {
    return mz_zip_reader_locate_file(const_cast<mz_zip_archive *>(&archive_), name.c_str(), nullptr, 0) >= 0;
}

std::vector<std::uint8_t> ZipReader::read(const std::string &name) const {
    const int index = mz_zip_reader_locate_file(const_cast<mz_zip_archive *>(&archive_), name.c_str(), nullptr, 0);
    if (index < 0) {
        fail("ZIP entry not found: " + name);
    }
    mz_zip_archive_file_stat stat{};
    if (!mz_zip_reader_file_stat(const_cast<mz_zip_archive *>(&archive_), static_cast<mz_uint>(index), &stat)) {
        fail("Cannot stat ZIP entry '" + name + "': " + last_error(archive_));
    }
    std::vector<std::uint8_t> data(static_cast<std::size_t>(stat.m_uncomp_size));
    if (!data.empty() && !mz_zip_reader_extract_to_mem(const_cast<mz_zip_archive *>(&archive_),
                                                       static_cast<mz_uint>(index), data.data(), data.size(), 0)) {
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

void ZipWriter::add(const std::string &name, const std::vector<std::uint8_t> &data) {
    add_bytes(name, data.data(), data.size());
}

void ZipWriter::add(const std::string &name, const std::string &data) {
    add_bytes(name, data.data(), data.size());
}

void ZipWriter::add_bytes(const std::string &name, const void *data, std::size_t size) {
    if (!open_) {
        fail("ZIP writer is not open");
    }
    if (deterministic_) {
        MZ_TIME_T fixed_time = static_cast<MZ_TIME_T>(315532800); // 1980-01-01 UTC
        if (!mz_zip_writer_add_mem_ex_v2(&archive_, name.c_str(), data, size, nullptr, 0, MZ_DEFAULT_COMPRESSION, 0, 0,
                                         &fixed_time, nullptr, 0, nullptr, 0)) {
            fail("Cannot add '" + name + "' to ZIP: " + last_error(archive_));
        }
        return;
    }
    if (!mz_zip_writer_add_mem(&archive_, name.c_str(), data, size, MZ_DEFAULT_COMPRESSION)) {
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
