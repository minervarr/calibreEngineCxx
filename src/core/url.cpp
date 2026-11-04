#include "ce/url.hpp"

#include <cctype>
#include <vector>

namespace ce {

namespace {

bool is_scheme_char(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) || c == '+' || c == '-' || c == '.';
}

int hex_value(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return 10 + (c - 'a');
    }
    if (c >= 'A' && c <= 'F') {
        return 10 + (c - 'A');
    }
    return -1;
}

} // namespace

std::string path_dirname(const std::string &path) {
    const auto pos = path.find_last_of('/');
    if (pos == std::string::npos) {
        return {};
    }
    return path.substr(0, pos);
}

std::string path_basename(const std::string &path) {
    const auto pos = path.find_last_of('/');
    if (pos == std::string::npos) {
        return path;
    }
    return path.substr(pos + 1);
}

std::string normalize_path(const std::string &path) {
    std::vector<std::string> parts;
    std::size_t start = 0;
    while (start <= path.size()) {
        auto end = path.find('/', start);
        if (end == std::string::npos) {
            end = path.size();
        }
        std::string part = path.substr(start, end - start);
        if (part.empty() || part == ".") {
            // skip
        } else if (part == "..") {
            if (!parts.empty()) {
                parts.pop_back();
            }
        } else {
            parts.push_back(std::move(part));
        }
        if (end == path.size()) {
            break;
        }
        start = end + 1;
    }
    std::string result;
    for (const auto &part : parts) {
        if (!result.empty()) {
            result += '/';
        }
        result += part;
    }
    return result;
}

std::string normalize_href_path(const std::string &path) {
    std::vector<std::string> parts;
    std::size_t start = 0;
    while (start <= path.size()) {
        auto end = path.find('/', start);
        if (end == std::string::npos) {
            end = path.size();
        }
        std::string part = path.substr(start, end - start);
        if (part.empty() || part == ".") {
            // skip
        } else if (part == "..") {
            if (!parts.empty() && parts.back() != "..") {
                parts.pop_back();
            } else {
                parts.push_back(std::move(part));
            }
        } else {
            parts.push_back(std::move(part));
        }
        if (end == path.size()) {
            break;
        }
        start = end + 1;
    }
    std::string result;
    for (const auto &part : parts) {
        if (!result.empty()) {
            result += '/';
        }
        result += part;
    }
    return result;
}

std::string path_join(const std::string &base, const std::string &child) {
    if (child.empty()) {
        return normalize_path(base);
    }
    if (!child.empty() && child[0] == '/') {
        return normalize_path(child.substr(1));
    }
    if (base.empty()) {
        return normalize_path(child);
    }
    return normalize_path(base + "/" + child);
}

std::string percent_decode(const std::string &text) {
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '%' && i + 2 < text.size()) {
            const int hi = hex_value(text[i + 1]);
            const int lo = hex_value(text[i + 2]);
            if (hi >= 0 && lo >= 0) {
                out.push_back(static_cast<char>((hi << 4) | lo));
                i += 2;
                continue;
            }
        }
        out.push_back(text[i]);
    }
    return out;
}

std::string percent_encode_path(const std::string &text) {
    static const char *hex = "0123456789ABCDEF";
    std::string out;
    for (const unsigned char c : text) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~' || c == '/') {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(hex[(c >> 4) & 0x0f]);
            out.push_back(hex[c & 0x0f]);
        }
    }
    return out;
}

bool is_external_url(const std::string &href) {
    if (href.rfind("//", 0) == 0) {
        return true;
    }
    const auto colon = href.find(':');
    if (colon == std::string::npos) {
        return false;
    }
    if (colon == 0) {
        return false;
    }
    for (std::size_t i = 0; i < colon; ++i) {
        if (!is_scheme_char(href[i])) {
            return false;
        }
    }
    return true;
}

std::string strip_fragment(const std::string &href, std::string &fragment) {
    const auto pos = href.find('#');
    if (pos == std::string::npos) {
        fragment.clear();
        return href;
    }
    fragment = href.substr(pos + 1);
    return href.substr(0, pos);
}

std::string resolve_href(const std::string &document_path, const std::string &href) {
    if (href.empty() || is_external_url(href)) {
        return href;
    }
    std::string fragment;
    std::string path = strip_fragment(href, fragment);
    if (path.empty()) {
        if (!fragment.empty()) {
            return document_path + "#" + fragment;
        }
        return document_path;
    }
    path = percent_decode(path);
    std::string result;
    if (!path.empty() && path[0] == '/') {
        result = normalize_path(path.substr(1));
    } else {
        result = path_join(path_dirname(document_path), path);
    }
    if (!fragment.empty()) {
        result += '#';
        result += fragment;
    }
    return result;
}

} // namespace ce
