#include "ce/html.hpp"

#include <lexbor/dom/interface.h>
#include <lexbor/dom/interfaces/character_data.h>
#include <lexbor/dom/interfaces/element.h>
#include <lexbor/html/html.h>

#include <cstring>
#include <utility>

#include "ce/error.hpp"

namespace ce {

namespace {

lxb_dom_node_t* as_node(void* node) {
    return static_cast<lxb_dom_node_t*>(node);
}

std::string to_string(const lxb_char_t* data, std::size_t length) {
    if (data == nullptr || length == 0) {
        return {};
    }
    return std::string(reinterpret_cast<const char*>(data), length);
}

lxb_dom_node_t* find_element(lxb_dom_node_t* node, std::string_view tag) {
    if (node == nullptr) {
        return nullptr;
    }
    if (node->type == LXB_DOM_NODE_TYPE_ELEMENT) {
        std::size_t length = 0;
        const auto* name = lxb_dom_element_local_name(lxb_dom_interface_element(node), &length);
        if (name != nullptr && std::string_view(reinterpret_cast<const char*>(name), length) == tag) {
            return node;
        }
    }
    for (lxb_dom_node_t* child = node->first_child; child != nullptr; child = child->next) {
        if (auto* found = find_element(child, tag)) {
            return found;
        }
    }
    return nullptr;
}

}  // namespace

HtmlDoc::~HtmlDoc() {
    destroy();
}

HtmlDoc::HtmlDoc(HtmlDoc&& other) noexcept : document_(other.document_) {
    other.document_ = nullptr;
}

HtmlDoc& HtmlDoc::operator=(HtmlDoc&& other) noexcept {
    if (this != &other) {
        destroy();
        document_ = other.document_;
        other.document_ = nullptr;
    }
    return *this;
}

void HtmlDoc::destroy() {
    if (document_ != nullptr) {
        lxb_html_document_destroy(static_cast<lxb_html_document_t*>(document_));
        document_ = nullptr;
    }
}

void HtmlDoc::parse(std::string_view html) {
    destroy();
    auto* document = lxb_html_document_create();
    if (document == nullptr) {
        fail("Cannot create HTML document");
    }
    const auto status = lxb_html_document_parse(document, reinterpret_cast<const lxb_char_t*>(html.data()), html.size());
    if (status != LXB_STATUS_OK) {
        lxb_html_document_destroy(document);
        fail("Cannot parse HTML document");
    }
    document_ = document;
}

bool HtmlDoc::Node::is_element() const {
    return node_ != nullptr && as_node(node_)->type == LXB_DOM_NODE_TYPE_ELEMENT;
}

bool HtmlDoc::Node::is_text() const {
    if (node_ == nullptr) {
        return false;
    }
    const auto type = as_node(node_)->type;
    return type == LXB_DOM_NODE_TYPE_TEXT || type == LXB_DOM_NODE_TYPE_CDATA_SECTION ||
           type == LXB_DOM_NODE_TYPE_CHARACTER_DATA;
}

std::string HtmlDoc::Node::tag() const {
    if (!is_element()) {
        return {};
    }
    std::size_t length = 0;
    const auto* name = lxb_dom_element_local_name(lxb_dom_interface_element(as_node(node_)), &length);
    return to_string(name, length);
}

std::string HtmlDoc::Node::text() const {
    if (!is_text()) {
        return {};
    }
    const auto* data = lxb_dom_interface_character_data(as_node(node_));
    return to_string(data->data.data, data->data.length);
}

std::optional<std::string> HtmlDoc::Node::attr(std::string_view name) const {
    if (!is_element()) {
        return std::nullopt;
    }
    std::size_t length = 0;
    const auto* value = lxb_dom_element_get_attribute(lxb_dom_interface_element(as_node(node_)),
                                                      reinterpret_cast<const lxb_char_t*>(name.data()), name.size(),
                                                      &length);
    if (value == nullptr) {
        return std::nullopt;
    }
    return to_string(value, length);
}

bool HtmlDoc::Node::has_attr(std::string_view name) const {
    return attr(name).has_value();
}

HtmlDoc::Node HtmlDoc::Node::first_child() const {
    if (node_ == nullptr) {
        return {};
    }
    return Node(as_node(node_)->first_child);
}

HtmlDoc::Node HtmlDoc::Node::next_sibling() const {
    if (node_ == nullptr) {
        return {};
    }
    return Node(as_node(node_)->next);
}

HtmlDoc::Node HtmlDoc::Node::parent() const {
    if (node_ == nullptr) {
        return {};
    }
    return Node(as_node(node_)->parent);
}

std::string HtmlDoc::Node::text_content() const {
    if (node_ == nullptr) {
        return {};
    }
    std::size_t length = 0;
    const auto* text = lxb_dom_node_text_content(as_node(node_), &length);
    return to_string(text, length);
}

HtmlDoc::Node HtmlDoc::Node::find_first(std::string_view tag_name) const {
    if (node_ == nullptr) {
        return {};
    }
    return Node(find_element(as_node(node_), tag_name));
}

HtmlDoc::Node HtmlDoc::document_node() const {
    if (document_ == nullptr) {
        return {};
    }
    return Node(lxb_dom_interface_node(static_cast<lxb_html_document_t*>(document_)));
}

HtmlDoc::Node HtmlDoc::body() const {
    const auto html = this->html();
    if (!html.valid()) {
        return {};
    }
    return html.find_first("body");
}

HtmlDoc::Node HtmlDoc::html() const {
    const auto root = document_node();
    if (!root.valid()) {
        return {};
    }
    return root.find_first("html");
}

}  // namespace ce
