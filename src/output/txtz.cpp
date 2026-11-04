#include "ce/txtz.hpp"

#include <filesystem>
#include <fstream>
#include <locale>
#include <sstream>
#include <string>
#include <string_view>

#include "ce/error.hpp"
#include "ce/version.hpp"
#include "ce/zip.hpp"

namespace ce {

namespace {

std::string xml_escape(std::string_view text) {
    std::string out;
    out.reserve(text.size() + 8);
    for (const char c : text) {
        switch (c) {
        case '&':
            out += "&amp;";
            break;
        case '<':
            out += "&lt;";
            break;
        case '>':
            out += "&gt;";
            break;
        case '"':
            out += "&quot;";
            break;
        case '\'':
            out += "&apos;";
            break;
        default:
            out.push_back(c);
            break;
        }
    }
    return out;
}

std::string convert_newlines(std::string text, const std::string &newline) {
    if (newline == "unix" || newline == "system") {
        return text;
    }
    const std::string replacement = newline == "windows" ? "\r\n" : "\r";
    std::string out;
    out.reserve(text.size() + text.size() / 20);
    for (const char c : text) {
        if (c == '\n') {
            out += replacement;
        } else {
            out.push_back(c);
        }
    }
    return out;
}

void write_bytes(const std::string &path, const void *data, std::size_t size) {
    const std::filesystem::path output(path);
    if (output.has_parent_path()) {
        std::filesystem::create_directories(output.parent_path());
    }
    std::ofstream stream(output, std::ios::binary);
    if (!stream) {
        fail("Cannot create file: " + path);
    }
    stream.write(static_cast<const char *>(data), static_cast<std::streamsize>(size));
    if (!stream) {
        fail("Cannot write file: " + path);
    }
}

void write_bytes(const std::string &path, const std::string &data) {
    write_bytes(path, data.data(), data.size());
}

void write_bytes(const std::string &path, const std::vector<std::uint8_t> &data) {
    write_bytes(path, data.data(), data.size());
}

const Identifier *primary_identifier(const Book &book) {
    if (!book.metadata.unique_identifier.empty()) {
        for (const auto &identifier : book.metadata.identifiers) {
            if (identifier.id == book.metadata.unique_identifier) {
                return &identifier;
            }
        }
    }
    for (const auto &identifier : book.metadata.identifiers) {
        if (identifier.scheme == "uuid") {
            return &identifier;
        }
    }
    if (!book.metadata.identifiers.empty()) {
        return &book.metadata.identifiers.front();
    }
    return nullptr;
}

std::string format_number(double value) {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << value;
    return out.str();
}

} // namespace

void write_text_file(const std::string &path, const std::string &text, const std::string &encoding,
                     const std::string &newline) {
    if (encoding != "utf-8" && encoding != "UTF-8") {
        fail("Unsupported output encoding: " + encoding + " (only UTF-8 is implemented)");
    }
    if (newline == "unix" || newline == "system") {
        write_bytes(path, text);
        return;
    }
    write_bytes(path, convert_newlines(text, newline));
}

void write_txtz(const std::string &path, const std::string &text, const std::vector<OutputImage> &images,
                const std::string &metadata_opf, const TxtzOptions &options) {
    if (options.encoding != "utf-8" && options.encoding != "UTF-8") {
        fail("Unsupported output encoding: " + options.encoding + " (only UTF-8 is implemented)");
    }
    ZipWriter zip;
    zip.open(path);
    zip.set_deterministic(options.deterministic);
    constexpr int TEXT_LEVEL = 3;
    if (options.newline == "unix" || options.newline == "system") {
        zip.add(options.text_name, text, TEXT_LEVEL);
    } else {
        zip.add(options.text_name, convert_newlines(text, options.newline), TEXT_LEVEL);
    }
    if (!images.empty()) {
        const auto slash = images.front().name.find('/');
        if (slash != std::string::npos) {
            zip.add(images.front().name.substr(0, slash + 1), std::vector<std::uint8_t>{});
        }
    }
    for (const auto &image : images) {
        if (image.item == nullptr) {
            fail("Missing image payload for '" + image.name + "'");
        }
        image.item->verify();
        if (image.item->compressed_data.empty()) {
            zip.add(image.name, image.item->data, 0);
            continue;
        }
        zip.add_raw(image.name, image.item->compressed_data, image.item->compression_method, image.item->crc32_value,
                    image.item->uncompressed_size);
    }
    zip.add("metadata.opf", metadata_opf, TEXT_LEVEL);
    zip.close();
}

void write_markdown_bundle(const std::string &path, const std::string &text, const std::vector<OutputImage> &images,
                           const std::string &image_dir, const std::string &newline) {
    write_text_file(path, text, "utf-8", newline);
    const std::filesystem::path parent = std::filesystem::path(path).parent_path();
    if (!images.empty()) {
        std::filesystem::path first = std::filesystem::path(images.front().name).parent_path();
        if (!first.empty()) {
            std::filesystem::create_directories(parent / first);
        }
    }
    for (const auto &image : images) {
        if (image.item == nullptr) {
            fail("Missing image payload for '" + image.name + "'");
        }
        const std::vector<std::uint8_t> bytes = image.item->decoded_bytes();
        std::filesystem::path image_path = parent / image.name;
        write_bytes(image_path.string(), bytes);
    }
    (void)image_dir;
}

std::string build_metadata_opf(const Book &book, const std::string &formatting, const std::string &cover_relpath) {
    const Identifier *primary = primary_identifier(book);

    std::string out;
    out += "<?xml version='1.0' encoding='utf-8'?>\n";
    out += "<metadata>\n";
    out += "  <dc-metadata xmlns:dc=\"http://purl.org/dc/elements/1.1/\" "
           "xmlns:oebpackage=\"http://openebook.org/namespaces/oeb-package/1.0/\">\n";
    out += "    <dc:Language>" + xml_escape(book.metadata.language) + "</dc:Language>\n";
    out += "    <dc:Title>" + xml_escape(book.metadata.title) + "</dc:Title>\n";
    if (!book.metadata.title_sort.empty()) {
        out += "    <dc:TitleSort>" + xml_escape(book.metadata.title_sort) + "</dc:TitleSort>\n";
    }
    for (const auto &author : book.metadata.authors) {
        out += "    <dc:Creator";
        if (!author.file_as.empty()) {
            out += " file-as=\"" + xml_escape(author.file_as) + "\"";
        }
        out += " role=\"" + xml_escape(author.role.empty() ? "aut" : author.role) + "\">";
        out += xml_escape(author.name);
        out += "</dc:Creator>\n";
    }
    if (primary != nullptr && !primary->value.empty()) {
        out += "    <dc:Identifier";
        if (!primary->id.empty()) {
            out += " id=\"" + xml_escape(primary->id) + "\"";
        }
        if (!primary->scheme.empty()) {
            out += " scheme=\"" + xml_escape(primary->scheme) + "\"";
        }
        out += ">";
        out += xml_escape(primary->value);
        out += "</dc:Identifier>\n";
    }
    if (!book.metadata.publisher.empty()) {
        out += "    <dc:Publisher>" + xml_escape(book.metadata.publisher) + "</dc:Publisher>\n";
    }
    if (!book.metadata.pubdate.empty()) {
        out += "    <dc:Date>" + xml_escape(book.metadata.pubdate) + "</dc:Date>\n";
    }
    if (!book.metadata.description.empty()) {
        out += "    <dc:Description>" + xml_escape(book.metadata.description) + "</dc:Description>\n";
    }
    for (const auto &subject : book.metadata.subjects) {
        out += "    <dc:Subject>" + xml_escape(subject) + "</dc:Subject>\n";
    }
    out += "    <dc:Contributor role=\"bkp\">calibreEngine " + std::string(CE_VERSION) + "</dc:Contributor>\n";
    out += "  </dc-metadata>\n";
    if (!cover_relpath.empty() || !book.metadata.series.empty()) {
        out += "  <x-metadata>\n";
        if (!book.metadata.series.empty()) {
            out += "    <meta name=\"calibre:series\" content=\"" + xml_escape(book.metadata.series) + "\"/>\n";
            if (book.metadata.series_index.has_value()) {
                out += "    <meta name=\"calibre:series_index\" content=\"" +
                       xml_escape(format_number(*book.metadata.series_index)) + "\"/>\n";
            }
        }
        if (!cover_relpath.empty()) {
            out += "    <meta name=\"cover\" content=\"cover\"/>\n";
        }
        out += "  </x-metadata>\n";
    }
    out += "  <text-formatting>" + xml_escape(formatting) + "</text-formatting>\n";
    if (!cover_relpath.empty()) {
        out += "  <cover-relpath-from-base>" + xml_escape(cover_relpath) + "</cover-relpath-from-base>\n";
    }
    out += "</metadata>\n";
    return out;
}

} // namespace ce
