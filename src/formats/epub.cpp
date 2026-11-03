#include "ce/epub.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <utility>

#include "ce/error.hpp"
#include "ce/html.hpp"
#include "ce/url.hpp"
#include "ce/xml.hpp"
#include "ce/zip.hpp"

namespace ce {

namespace {

std::string attr_any(const pugi::xml_node &node, std::initializer_list<const char *> names) {
    for (const char *name : names) {
        const auto value = attr_value(node, name);
        if (!value.empty()) {
            return value;
        }
    }
    return {};
}

std::string text_of(const pugi::xml_node &node) {
    std::string result;
    for (const auto &child : node.children()) {
        if (child.type() == pugi::node_pcdata || child.type() == pugi::node_cdata) {
            result += child.value();
        } else if (child.type() == pugi::node_element) {
            result += text_of(child);
        }
    }
    return trim(std::move(result));
}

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
        if (unit >= 0xd800 && unit <= 0xdbff && i + 3 < data.size()) {
            const std::uint32_t low = read_unit(i + 2);
            if (low >= 0xdc00 && low <= 0xdfff) {
                unit = 0x10000 + ((unit - 0xd800) << 10) + (low - 0xdc00);
                i += 2;
            }
        }
        append_utf8(out, unit);
    }
    return out;
}

std::string find_cover_href(const Book &book) {
    if (!book.metadata.cover_id.empty()) {
        if (const auto *item = book.manifest_by_id(book.metadata.cover_id)) {
            return item->href;
        }
    }
    for (const auto &item : book.manifest) {
        if (item.has_property("cover-image")) {
            return item.href;
        }
    }
    return {};
}

std::vector<HtmlDoc::Node> html_children(const HtmlDoc::Node &node, std::string_view tag) {
    std::vector<HtmlDoc::Node> result;
    for (auto child = node.first_child(); child.valid(); child = child.next_sibling()) {
        if (child.is_element() && child.tag() == tag) {
            result.push_back(child);
        }
    }
    return result;
}

std::string direct_title(const HtmlDoc::Node &node) {
    for (auto child = node.first_child(); child.valid(); child = child.next_sibling()) {
        if (child.is_element() && (child.tag() == "a" || child.tag() == "span")) {
            return trim(child.text_content());
        }
    }
    return trim(node.text_content());
}

std::vector<TocEntry> parse_nav_list(const HtmlDoc::Node &list, const std::string &base_href) {
    std::vector<TocEntry> result;
    for (const auto &item : html_children(list, "li")) {
        TocEntry entry;
        entry.title = direct_title(item);
        for (const auto &link : html_children(item, "a")) {
            if (const auto href = link.attr("href")) {
                entry.href = resolve_href(base_href, *href);
                break;
            }
        }
        for (const auto &nested : html_children(item, "ol")) {
            entry.children = parse_nav_list(nested, base_href);
        }
        if (!entry.title.empty()) {
            result.push_back(std::move(entry));
        }
    }
    return result;
}

std::vector<TocEntry> parse_nav_document(const std::string &html, const std::string &base_href) {
    HtmlDoc document;
    document.parse(html);
    std::vector<HtmlDoc::Node> navs;
    std::function<void(const HtmlDoc::Node &)> find_nav = [&](const HtmlDoc::Node &node) {
        if (!node.valid()) {
            return;
        }
        if (node.is_element() && node.tag() == "nav") {
            navs.push_back(node);
        }
        for (auto child = node.first_child(); child.valid(); child = child.next_sibling()) {
            find_nav(child);
        }
    };
    find_nav(document.document_node());
    HtmlDoc::Node chosen;
    for (const auto &nav : navs) {
        const auto type = nav.attr("epub:type");
        if (type.has_value() && type->find("toc") != std::string::npos) {
            chosen = nav;
            break;
        }
        if (!chosen.valid()) {
            chosen = nav;
        }
    }
    if (!chosen.valid()) {
        return {};
    }
    for (const auto &list : html_children(chosen, "ol")) {
        auto entries = parse_nav_list(list, base_href);
        if (!entries.empty()) {
            return entries;
        }
    }
    return {};
}

TocEntry parse_ncx_point(const pugi::xml_node &node, const std::string &base_href) {
    TocEntry entry;
    if (const auto label = child_local(node, "navLabel")) {
        if (const auto text = child_local(label, "text")) {
            entry.title = text_of(text);
        }
    }
    if (entry.title.empty()) {
        entry.title = attr_value(node, "id");
    }
    if (const auto content = child_local(node, "content")) {
        entry.href = resolve_href(base_href, attr_value(content, "src"));
    }
    for (const auto &child : children_local(node, "navPoint")) {
        entry.children.push_back(parse_ncx_point(child, base_href));
    }
    return entry;
}

std::vector<TocEntry> parse_ncx(const std::string &xml, const std::string &base_href) {
    XmlDoc document;
    document.load(xml, "toc.ncx");
    const auto nav_map = child_local(document.root(), "navMap");
    if (!nav_map) {
        return {};
    }
    std::vector<TocEntry> result;
    for (const auto &child : children_local(nav_map, "navPoint")) {
        auto entry = parse_ncx_point(child, base_href);
        if (!entry.title.empty()) {
            result.push_back(std::move(entry));
        }
    }
    return result;
}

void read_toc(Book &book, const Log &log) {
    for (const auto &item : book.manifest) {
        if (!item.has_property("nav") || !is_html_media_type(item.media_type) || item.data.empty()) {
            continue;
        }
        try {
            auto entries = parse_nav_document(item.text(), item.href);
            if (!entries.empty()) {
                book.toc = std::move(entries);
                return;
            }
        } catch (const std::exception &error) {
            log.warn(std::string("Cannot parse EPUB navigation document ") + item.href + ": " + error.what());
        }
    }

    const ManifestItem *ncx = nullptr;
    if (!book.toc_id_.empty()) {
        ncx = book.manifest_by_id(book.toc_id_);
    }
    if (ncx == nullptr) {
        for (const auto &item : book.manifest) {
            if (item.media_type == "application/x-dtbncx+xml") {
                ncx = &item;
                break;
            }
        }
    }
    if (ncx == nullptr || ncx->data.empty()) {
        return;
    }
    try {
        book.toc = parse_ncx(ncx->text(), ncx->href);
    } catch (const std::exception &error) {
        log.warn(std::string("Cannot parse NCX ") + ncx->href + ": " + error.what());
    }
}

} // namespace

bool ManifestItem::has_property(std::string_view name) const {
    std::size_t start = 0;
    while (start < properties.size()) {
        auto end = properties.find(' ', start);
        if (end == std::string::npos) {
            end = properties.size();
        }
        if (properties.substr(start, end - start) == name) {
            return true;
        }
        start = end + 1;
    }
    return false;
}

std::string ManifestItem::text() const {
    return decode_text(data);
}

const ManifestItem *Book::manifest_by_id(std::string_view id) const {
    for (const auto &item : manifest) {
        if (item.id == id) {
            return &item;
        }
    }
    return nullptr;
}

const ManifestItem *Book::manifest_by_href(std::string_view href) const {
    const std::string normalized = normalize_path(std::string(href));
    for (const auto &item : manifest) {
        if (item.href == normalized) {
            return &item;
        }
    }
    return nullptr;
}

std::size_t Book::manifest_index_by_href(std::string_view href) const {
    const std::string normalized = normalize_path(std::string(href));
    for (std::size_t i = 0; i < manifest.size(); ++i) {
        if (manifest[i].href == normalized) {
            return i;
        }
    }
    return static_cast<std::size_t>(-1);
}

std::string Book::cover_href() const {
    return cover_href_;
}

std::string decode_text(const std::vector<std::uint8_t> &data) {
    if (data.size() >= 3 && data[0] == 0xef && data[1] == 0xbb && data[2] == 0xbf) {
        return std::string(reinterpret_cast<const char *>(data.data() + 3), data.size() - 3);
    }
    if (data.size() >= 2 && data[0] == 0xff && data[1] == 0xfe) {
        return decode_utf16(data, 2, true);
    }
    if (data.size() >= 2 && data[0] == 0xfe && data[1] == 0xff) {
        return decode_utf16(data, 2, false);
    }
    if (!data.empty()) {
        return std::string(reinterpret_cast<const char *>(data.data()), data.size());
    }
    return {};
}

bool is_html_media_type(std::string_view media_type) {
    return media_type == "application/xhtml+xml" || media_type == "text/html" ||
           media_type == "application/x-dtbook+xml";
}

bool is_css_media_type(std::string_view media_type) {
    return media_type == "text/css" || media_type == "text/x-oeb1-css";
}

bool is_image_media_type(std::string_view media_type) {
    return media_type == "image/jpeg" || media_type == "image/jpg" || media_type == "image/png" ||
           media_type == "image/gif" || media_type == "image/svg+xml" || media_type == "image/webp" ||
           media_type == "image/avif" || media_type == "image/jxl";
}

Book EpubReader::read(const std::string &path, const Log &log) {
    Book book;
    book.source_path = path;

    ZipReader zip;
    zip.open(path);

    if (zip.has("META-INF/rights.xml")) {
        fail("This EPUB uses Adobe DRM, which is not supported");
    }
    if (zip.has("META-INF/encryption.xml")) {
        XmlDoc encryption;
        encryption.load(decode_text(zip.read("META-INF/encryption.xml")), "META-INF/encryption.xml");
        const auto encrypted = descendants_local(encryption.root(), "EncryptedData");
        const auto methods = descendants_local(encryption.root(), "EncryptionMethod");
        if (!encrypted.empty() && methods.empty()) {
            fail("This EPUB contains encrypted content, which is not supported");
        }
        for (const auto &method : methods) {
            const std::string algorithm = attr_value(method, "Algorithm");
            if (algorithm != "http://www.idpf.org/2008/embedding" && algorithm != "http://ns.adobe.com/pdf/enc#RC") {
                fail("This EPUB contains encrypted content, which is not supported");
            }
        }
    }

    if (!zip.has("META-INF/container.xml")) {
        fail("Not a valid EPUB: missing META-INF/container.xml");
    }
    XmlDoc container;
    container.load(decode_text(zip.read("META-INF/container.xml")), "META-INF/container.xml");

    std::string opf_path;
    for (const auto &rootfile : descendants_local(container.root(), "rootfile")) {
        opf_path = attr_value(rootfile, "full-path");
        if (!opf_path.empty()) {
            break;
        }
    }
    if (opf_path.empty()) {
        fail("Not a valid EPUB: container.xml has no rootfile");
    }
    book.opf_path = normalize_path(percent_decode(opf_path));
    book.opf_dir = path_dirname(book.opf_path);
    if (book.opf_dir == ".") {
        book.opf_dir.clear();
    }

    log.debug("OPF: " + book.opf_path);
    read_opf(book, zip.read(book.opf_path), log);
    if (book.metadata.title.empty()) {
        book.metadata.title = std::filesystem::path(path).stem().string();
    }
    if (book.metadata.authors.empty()) {
        book.metadata.authors.push_back(Author{"Unknown", {}, "aut"});
    }
    if (book.metadata.language.empty()) {
        book.metadata.language = "und";
    }
    load_manifest_data(book, path, log);
    read_toc(book, log);
    book.cover_href_ = find_cover_href(book);
    return book;
}

void EpubReader::read_opf(Book &book, const std::vector<std::uint8_t> &opf_data, const Log &log) {
    XmlDoc doc;
    doc.load(decode_text(opf_data), book.opf_path);
    const auto root = doc.root();
    if (!root) {
        fail("Cannot read OPF: empty document");
    }

    const auto metadata = child_local(root, "metadata");
    if (metadata) {
        for (const auto &node : metadata.children()) {
            if (node.type() != pugi::node_element) {
                continue;
            }
            const std::string name = local_name(node.name());
            if (name == "title") {
                if (book.metadata.title.empty()) {
                    book.metadata.title = text_of(node);
                    book.metadata.title_sort = attr_any(node, {"file-as", "opf:file-as"});
                }
            } else if (name == "creator") {
                Author author;
                author.name = text_of(node);
                author.file_as = attr_any(node, {"file-as", "opf:file-as"});
                author.role = attr_any(node, {"role", "opf:role"});
                if (author.role.empty()) {
                    author.role = "aut";
                }
                if (!author.name.empty()) {
                    book.metadata.authors.push_back(std::move(author));
                }
            } else if (name == "language") {
                if (book.metadata.language.empty()) {
                    book.metadata.language = text_of(node);
                }
            } else if (name == "identifier") {
                Identifier identifier;
                identifier.value = text_of(node);
                identifier.scheme = attr_any(node, {"scheme", "opf:scheme"});
                for (auto &c : identifier.scheme) {
                    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                }
                if (identifier.scheme.empty() && identifier.value.rfind("urn:uuid:", 0) == 0) {
                    identifier.scheme = "uuid";
                }
                if (identifier.scheme == "uuid" && identifier.value.rfind("urn:uuid:", 0) == 0) {
                    identifier.value = identifier.value.substr(9);
                }
                if (!identifier.value.empty()) {
                    book.metadata.identifiers.push_back(std::move(identifier));
                }
            } else if (name == "publisher") {
                if (book.metadata.publisher.empty()) {
                    book.metadata.publisher = text_of(node);
                }
            } else if (name == "date") {
                if (book.metadata.pubdate.empty()) {
                    book.metadata.pubdate = text_of(node);
                }
            } else if (name == "description") {
                if (book.metadata.description.empty()) {
                    book.metadata.description = text_of(node);
                }
            } else if (name == "subject") {
                const std::string subject = text_of(node);
                if (!subject.empty()) {
                    book.metadata.subjects.push_back(subject);
                }
            } else if (name == "meta") {
                const std::string meta_name = attr_any(node, {"name", "property"});
                if (meta_name == "cover") {
                    book.metadata.cover_id = attr_value(node, "content");
                } else if (meta_name == "calibre:series" || meta_name == "belongs-to-collection") {
                    std::string value = text_of(node);
                    if (value.empty()) {
                        value = attr_value(node, "content");
                    }
                    if (book.metadata.series.empty()) {
                        book.metadata.series = value;
                    }
                } else if (meta_name == "calibre:series_index" || meta_name == "group-position") {
                    std::string value = text_of(node);
                    if (value.empty()) {
                        value = attr_value(node, "content");
                    }
                    if (!value.empty()) {
                        try {
                            book.metadata.series_index = std::stod(value);
                        } catch (...) {
                        }
                    }
                } else if (meta_name == "calibre:title_sort") {
                    const std::string value = attr_value(node, "content");
                    if (!value.empty()) {
                        book.metadata.title_sort = value;
                    }
                }
            }
        }
    }

    const auto manifest = child_local(root, "manifest");
    if (manifest) {
        for (const auto &node : children_local(manifest, "item")) {
            ManifestItem item;
            item.id = attr_value(node, "id");
            item.href = normalize_path(percent_decode(attr_value(node, "href")));
            item.media_type = attr_value(node, "media-type");
            item.properties = attr_value(node, "properties");
            if (!item.id.empty() && !item.href.empty()) {
                book.manifest.push_back(std::move(item));
            }
        }
    }
    if (book.manifest.empty()) {
        fail("OPF contains no manifest items");
    }

    std::string toc_id;
    const auto spine = child_local(root, "spine");
    if (spine) {
        toc_id = attr_value(spine, "toc");
        for (const auto &node : children_local(spine, "itemref")) {
            SpineItem item;
            item.idref = attr_value(node, "idref");
            item.linear = attr_value(node, "linear") != "no";
            if (item.idref.empty()) {
                continue;
            }
            const auto *manifest_item = book.manifest_by_id(item.idref);
            if (manifest_item == nullptr) {
                log.warn("Spine item references missing manifest id: " + item.idref);
                continue;
            }
            item.manifest_index = book.manifest_index_by_href(manifest_item->href);
            if (item.manifest_index == static_cast<std::size_t>(-1)) {
                continue;
            }
            book.spine.push_back(std::move(item));
        }
    }
    if (book.spine.empty()) {
        log.warn("OPF spine is empty; using all HTML manifest items in order");
        for (std::size_t i = 0; i < book.manifest.size(); ++i) {
            if (is_html_media_type(book.manifest[i].media_type)) {
                book.spine.push_back(SpineItem{book.manifest[i].id, true, i});
            }
        }
    }

    book.toc_id_ = toc_id;

    const auto guide = child_local(root, "guide");
    if (guide) {
        for (const auto &node : children_local(guide, "reference")) {
            if (attr_value(node, "type") == "cover") {
                const std::string href = normalize_path(percent_decode(attr_value(node, "href")));
                if (!href.empty()) {
                    if (const auto *item = book.manifest_by_href(href);
                        item != nullptr && is_image_media_type(item->media_type)) {
                        book.metadata.cover_id = item->id;
                    }
                }
            }
        }
    }
}

void EpubReader::load_manifest_data(Book &book, const std::string &epub_path, const Log &log) {
    ZipReader zip;
    zip.open(epub_path);
    for (auto &item : book.manifest) {
        const std::string archive_path = path_join(book.opf_dir, item.href);
        if (!zip.has(archive_path)) {
            log.warn("Manifest item missing from EPUB: " + archive_path);
            continue;
        }
        item.data = zip.read(archive_path);
    }
}

} // namespace ce
