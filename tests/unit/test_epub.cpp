#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <filesystem>
#include <string>
#include <vector>

#include "ce/epub.hpp"
#include "ce/markdown.hpp"
#include "ce/zip.hpp"

namespace {

std::string temp_epub_path() {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    return (std::filesystem::temp_directory_path() / ("ce_epub_test_" + std::to_string(stamp) + ".epub")).string();
}

void add_text(ce::ZipWriter &zip, const std::string &name, const std::string &data) {
    zip.add(name, data);
}

std::string make_epub(const std::string &path) {
    ce::ZipWriter zip;
    zip.open(path);
    add_text(zip, "META-INF/container.xml",
             "<?xml version='1.0'?><container xmlns='urn:oasis:names:tc:opendocument:xmlns:container' "
             "version='1.0'><rootfiles><rootfile full-path='OEBPS/content.opf' "
             "media-type='application/oebps-package+xml'/></rootfiles></container>");
    add_text(zip, "OEBPS/content.opf",
             "<?xml version='1.0' encoding='utf-8'?>"
             "<package xmlns='http://www.idpf.org/2007/opf' version='2.0' unique-identifier='id'>"
             "<metadata xmlns:dc='http://purl.org/dc/elements/1.1/' xmlns:opf='http://www.idpf.org/2007/opf'>"
             "<dc:title>Test Book</dc:title><dc:creator opf:file-as='Author, Test'>Test Author</dc:creator>"
             "<dc:language>en</dc:language><dc:identifier id='id' opf:scheme='uuid'>uuid-123</dc:identifier>"
             "<meta name='cover' content='cover'/></metadata>"
             "<manifest>"
             "<item id='ch1' href='ch1.xhtml' media-type='application/xhtml+xml'/>"
             "<item id='style' href='style.css' media-type='text/css'/>"
             "<item id='ncx' href='toc.ncx' media-type='application/x-dtbncx+xml'/>"
             "<item id='cover' href='img/cover.jpg' media-type='image/jpeg'/>"
             "</manifest><spine toc='ncx'><itemref idref='ch1'/></spine></package>");
    add_text(zip, "OEBPS/toc.ncx",
             "<?xml version='1.0' encoding='utf-8'?><ncx xmlns='http://www.daisy.org/z3986/2005/ncx/'>"
             "<navMap><navPoint id='n1'><navLabel><text>Chapter One</text></navLabel>"
             "<content src='ch1.xhtml'/></navPoint></navMap></ncx>");
    add_text(zip, "OEBPS/ch1.xhtml",
             "<?xml version='1.0' encoding='utf-8'?><html xmlns='http://www.w3.org/1999/xhtml'><head>"
             "<link rel='stylesheet' href='style.css'/></head><body><h1>Chapter One</h1>"
             "<p>Hello <b>world</b>.</p><ul><li>one</li><li>two</li></ul>"
             "<p><img src='img/cover.jpg' alt='Cover'/></p></body></html>");
    add_text(zip, "OEBPS/style.css", "h1 { font-size: 2em; } p { margin: 1em 0; }");
    zip.add("OEBPS/img/cover.jpg", std::vector<std::uint8_t>{0xff, 0xd8, 0xff, 0xd9});
    zip.close();
    return path;
}

} // namespace

TEST_CASE("reads a minimal EPUB") {
    const std::string path = temp_epub_path();
    make_epub(path);
    ce::Log log(0);
    const ce::Book book = ce::EpubReader::read(path, log);
    REQUIRE(book.metadata.title == "Test Book");
    REQUIRE(book.metadata.authors.size() == 1);
    REQUIRE(book.metadata.authors[0].name == "Test Author");
    REQUIRE(book.metadata.authors[0].file_as == "Author, Test");
    REQUIRE(book.spine.size() == 1);
    REQUIRE(book.cover_href() == "img/cover.jpg");
    REQUIRE(book.toc.size() == 1);
    REQUIRE(book.toc[0].title == "Chapter One");
    REQUIRE(book.toc[0].href == "ch1.xhtml");
    REQUIRE(book.manifest_by_href("ch1.xhtml") != nullptr);
    std::filesystem::remove(path);
}

TEST_CASE("renders EPUB HTML as Markdown with images") {
    const std::string path = temp_epub_path();
    make_epub(path);
    ce::Log log(0);
    const ce::Book book = ce::EpubReader::read(path, log);
    ce::MarkdownOptions options;
    options.keep_images = true;
    options.keep_links = true;
    options.image_prefix = "images";
    options.inline_toc = true;
    const auto rendered = ce::MarkdownRenderer::render(book, options, log);
    REQUIRE(rendered.text.find("# Table of Contents") != std::string::npos);
    REQUIRE(rendered.text.find("- Chapter One") != std::string::npos);
    REQUIRE(rendered.text.find("# Chapter One") != std::string::npos);
    REQUIRE(rendered.text.find("Hello **world**.") != std::string::npos);
    REQUIRE(rendered.text.find("- one") != std::string::npos);
    REQUIRE(rendered.text.find("![Cover](images/000000.jpg)") != std::string::npos);
    REQUIRE(rendered.used_images.size() == 1);
    const auto images = ce::collect_images(book, rendered.used_images, "images");
    REQUIRE(images.size() == 1);
    REQUIRE(images[0].name == "images/000000.jpg");
    std::filesystem::remove(path);
}
