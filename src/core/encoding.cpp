#include "ce/encoding.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "ce/error.hpp"

namespace ce {

namespace {

void append_utf8(std::string &out, std::uint32_t codepoint) {
    if (codepoint <= 0x7f) {
        out.push_back(static_cast<char>(codepoint));
    } else if (codepoint <= 0x7ff) {
        out.push_back(static_cast<char>(0xc0 | (codepoint >> 6)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
    } else if (codepoint <= 0xffff) {
        out.push_back(static_cast<char>(0xe0 | (codepoint >> 12)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3f)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
    } else {
        out.push_back(static_cast<char>(0xf0 | (codepoint >> 18)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3f)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3f)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
    }
}

char lower_byte(char c) {
    const auto value = static_cast<unsigned char>(c);
    if (value >= 'A' && value <= 'Z') {
        return static_cast<char>(value - 'A' + 'a');
    }
    return c;
}

std::string lower_ascii(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (const char c : text) {
        out.push_back(lower_byte(c));
    }
    return out;
}

bool is_space(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' || c == '\v';
}

std::string_view trim(std::string_view text) {
    std::size_t begin = 0;
    while (begin < text.size() && is_space(text[begin])) {
        ++begin;
    }
    std::size_t end = text.size();
    while (end > begin && is_space(text[end - 1])) {
        --end;
    }
    return text.substr(begin, end - begin);
}

std::size_t find_ci(std::string_view haystack, std::string_view needle, std::size_t start = 0) {
    if (needle.empty() || start >= haystack.size()) {
        return std::string_view::npos;
    }
    for (std::size_t i = start; i + needle.size() <= haystack.size(); ++i) {
        bool match = true;
        for (std::size_t j = 0; j < needle.size(); ++j) {
            if (lower_byte(haystack[i + j]) != lower_byte(needle[j])) {
                match = false;
                break;
            }
        }
        if (match) {
            return i;
        }
    }
    return std::string_view::npos;
}

bool is_name_char(char c) {
    const auto value = static_cast<unsigned char>(c);
    return (value >= 'a' && value <= 'z') || (value >= 'A' && value <= 'Z') || (value >= '0' && value <= '9') ||
           c == '.' || c == '_' || c == '-' || c == ':' || c == '+';
}

std::string parse_encoding_value(std::string_view text, std::size_t position) {
    while (position < text.size() && is_space(text[position])) {
        ++position;
    }
    if (position < text.size() && text[position] == '=') {
        ++position;
        while (position < text.size() && is_space(text[position])) {
            ++position;
        }
    }
    if (position < text.size() && (text[position] == '"' || text[position] == '\'')) {
        ++position;
    }
    const std::size_t begin = position;
    while (position < text.size() && is_name_char(text[position])) {
        ++position;
    }
    if (position == begin) {
        return {};
    }
    return lower_ascii(text.substr(begin, position - begin));
}

std::string detect_declared_encoding(const std::vector<std::uint8_t> &data, std::size_t offset) {
    if (offset >= data.size()) {
        return {};
    }
    const std::size_t available = std::min<std::size_t>(data.size() - offset, 4096);
    const std::string_view view(reinterpret_cast<const char *>(data.data() + offset), available);

    const auto xml = find_ci(view, "<?xml");
    if (xml != std::string_view::npos && trim(view.substr(0, xml)).empty()) {
        const auto end = view.find("?>", xml);
        const std::string_view declaration =
            view.substr(xml, end == std::string_view::npos ? view.size() - xml : end - xml);
        const auto encoding = find_ci(declaration, "encoding");
        if (encoding != std::string_view::npos) {
            const std::string value = parse_encoding_value(declaration, encoding + 8);
            if (!value.empty()) {
                return value;
            }
        }
    }

    const auto charset = find_ci(view, "charset");
    if (charset != std::string_view::npos) {
        const std::string value = parse_encoding_value(view, charset + 7);
        if (!value.empty()) {
            return value;
        }
    }

    return {};
}

std::string decode_utf16(const std::vector<std::uint8_t> &data, std::size_t offset, bool little_endian) {
    std::string out;
    out.reserve(data.size());
    auto read_unit = [&data, little_endian](std::size_t index) -> std::uint32_t {
        if (index + 1 >= data.size()) {
            return 0;
        }
        if (little_endian) {
            return static_cast<std::uint32_t>(data[index]) | (static_cast<std::uint32_t>(data[index + 1]) << 8);
        }
        return (static_cast<std::uint32_t>(data[index]) << 8) | static_cast<std::uint32_t>(data[index + 1]);
    };
    for (std::size_t i = offset; i + 1 < data.size(); i += 2) {
        std::uint32_t unit = read_unit(i);
        if (unit >= 0xd800 && unit <= 0xdbff) {
            if (i + 3 < data.size()) {
                const std::uint32_t low = read_unit(i + 2);
                if (low >= 0xdc00 && low <= 0xdfff) {
                    unit = 0x10000 + ((unit - 0xd800) << 10) + (low - 0xdc00);
                    i += 2;
                } else {
                    unit = 0xfffd;
                }
            } else {
                unit = 0xfffd;
            }
        } else if (unit >= 0xdc00 && unit <= 0xdfff) {
            unit = 0xfffd;
        }
        append_utf8(out, unit);
    }
    return out;
}

std::uint32_t windows_1252_codepoint(std::uint8_t byte) {
    static constexpr std::uint32_t high[32] = {
        0x20ac, 0xfffd, 0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021, 0x02c6, 0x2030, 0x0160,
        0x2039, 0x0152, 0xfffd, 0x017d, 0xfffd, 0xfffd, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022,
        0x2013, 0x2014, 0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, 0xfffd, 0x017e, 0x0178,
    };
    if (byte >= 0x80 && byte <= 0x9f) {
        return high[byte - 0x80];
    }
    return byte;
}

std::string decode_windows_1252(const std::vector<std::uint8_t> &data, std::size_t offset) {
    std::string out;
    out.reserve(data.size() - offset);
    for (std::size_t i = offset; i < data.size(); ++i) {
        append_utf8(out, windows_1252_codepoint(data[i]));
    }
    return out;
}

std::string decode_latin1(const std::vector<std::uint8_t> &data, std::size_t offset) {
    std::string out;
    out.reserve(data.size() - offset);
    for (std::size_t i = offset; i < data.size(); ++i) {
        append_utf8(out, data[i]);
    }
    return out;
}

std::string normalize_encoding(std::string_view raw) {
    std::string out;
    out.reserve(raw.size());
    for (const char c : raw) {
        if (is_space(c) || c == '"' || c == '\'' || c == ';') {
            continue;
        }
        out.push_back(lower_byte(c));
    }
    return out;
}

bool is_utf16_name(const std::string &name) {
    return name == "utf-16" || name == "utf16" || name == "ucs-2" || name == "ucs2";
}

bool is_utf16le_name(const std::string &name) {
    return name == "utf-16le" || name == "utf16le" || name == "utf-16-le" || name == "utf16-le";
}

bool is_utf16be_name(const std::string &name) {
    return name == "utf-16be" || name == "utf16be" || name == "utf-16-be" || name == "utf16-be";
}

bool is_utf8_name(const std::string &name) {
    return name == "utf-8" || name == "utf8" || name == "unicode-1-1-utf-8";
}

bool is_windows1252_name(const std::string &name) {
    return name == "windows-1252" || name == "windows1252" || name == "cp1252" || name == "cp-1252" ||
           name == "win-1252" || name == "x-cp1252";
}

bool is_latin1_name(const std::string &name) {
    return name == "iso-8859-1" || name == "iso8859-1" || name == "iso_8859-1" || name == "latin1" ||
           name == "latin-1" || name == "l1";
}

bool is_ascii_name(const std::string &name) {
    return name == "us-ascii" || name == "ascii";
}

bool utf16_little_endian(const std::vector<std::uint8_t> &data, std::size_t offset) {
    if (offset + 1 < data.size()) {
        if (data[offset] == 0x3c && data[offset + 1] == 0x00) {
            return true;
        }
        if (data[offset] == 0x00 && data[offset + 1] == 0x3c) {
            return false;
        }
    }
    return true;
}

std::string decode_named(const std::vector<std::uint8_t> &data, std::size_t offset, const std::string &name) {
    if (is_utf8_name(name) || is_ascii_name(name)) {
        return std::string(reinterpret_cast<const char *>(data.data() + offset), data.size() - offset);
    }
    if (is_utf16le_name(name)) {
        return decode_utf16(data, offset, true);
    }
    if (is_utf16be_name(name)) {
        return decode_utf16(data, offset, false);
    }
    if (is_utf16_name(name)) {
        return decode_utf16(data, offset, utf16_little_endian(data, offset));
    }
    if (is_windows1252_name(name)) {
        return decode_windows_1252(data, offset);
    }
    if (is_latin1_name(name)) {
        return decode_latin1(data, offset);
    }
    fail("Unsupported text encoding: " + name);
}

} // namespace

std::string decode_text(const std::vector<std::uint8_t> &data) {
    return decode_text(data, {});
}

std::string decode_text(const std::vector<std::uint8_t> &data, std::string_view encoding) {
    if (data.empty()) {
        return {};
    }

    std::size_t offset = 0;
    std::string name = normalize_encoding(encoding);

    if (data.size() >= 3 && data[0] == 0xef && data[1] == 0xbb && data[2] == 0xbf) {
        offset = 3;
        name = "utf-8";
    } else if (data.size() >= 2 && data[0] == 0xff && data[1] == 0xfe) {
        offset = 2;
        name = "utf-16le";
    } else if (data.size() >= 2 && data[0] == 0xfe && data[1] == 0xff) {
        offset = 2;
        name = "utf-16be";
    } else if (data.size() >= 4 && data[0] == 0x3c && data[1] == 0x00 &&
               (data[2] == 0x3f || data[2] == 0x21 || data[2] == 0x68) && data[3] == 0x00) {
        name = "utf-16le";
    } else if (data.size() >= 4 && data[0] == 0x00 && data[1] == 0x3c && data[2] == 0x00 &&
               (data[3] == 0x3f || data[3] == 0x21 || data[3] == 0x68)) {
        name = "utf-16be";
    }

    if (name.empty()) {
        name = detect_declared_encoding(data, offset);
    }
    if (name.empty()) {
        name = "utf-8";
    }
    return decode_named(data, offset, name);
}

} // namespace ce
