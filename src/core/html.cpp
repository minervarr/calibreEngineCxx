#include "ce/html.hpp"

#include <lexbor/dom/interface.h>
#include <lexbor/dom/interfaces/character_data.h>
#include <lexbor/dom/interfaces/element.h>
#include <lexbor/html/html.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ce/error.hpp"

namespace ce {

namespace {

lxb_dom_node_t *as_node(void *node) {
    return static_cast<lxb_dom_node_t *>(node);
}

bool contains_ascii_case_insensitive(std::string_view text, std::string_view needle) {
    if (needle.empty()) {
        return true;
    }
    const auto lower = [](unsigned char c) { return static_cast<char>(std::tolower(c)); };
    for (std::size_t i = 0; i + needle.size() <= text.size(); ++i) {
        bool match = true;
        for (std::size_t j = 0; j < needle.size(); ++j) {
            if (lower(static_cast<unsigned char>(text[i + j])) != lower(static_cast<unsigned char>(needle[j]))) {
                match = false;
                break;
            }
        }
        if (match) {
            return true;
        }
    }
    return false;
}

bool is_pagebreak_marker(lxb_dom_node_t *node) {
    if (node == nullptr || node->type != LXB_DOM_NODE_TYPE_ELEMENT) {
        return false;
    }
    std::size_t tag_length = 0;
    const auto *tag = lxb_dom_element_local_name(lxb_dom_interface_element(node), &tag_length);
    if (tag != nullptr) {
        const std::string_view name(reinterpret_cast<const char *>(tag), tag_length);
        if (name == "html" || name == "head" || name == "body") {
            return false;
        }
    }
    std::size_t length = 0;
    const auto *value = lxb_dom_element_get_attribute(lxb_dom_interface_element(node),
                                                      reinterpret_cast<const lxb_char_t *>("epub:type"),
                                                      sizeof("epub:type") - 1, &length);
    if (value == nullptr) {
        return false;
    }
    return contains_ascii_case_insensitive(std::string_view(reinterpret_cast<const char *>(value), length),
                                           "pagebreak");
}

// Validates the parsed tree before any recursive pass. Returns an empty
// string on success; otherwise a message naming the exceeded limit. Keeping
// this iterative means the check itself cannot overflow the stack.
std::string check_tree_limits(lxb_dom_node_t *root, const TreeLimits &limits) {
    if (root == nullptr) {
        return {};
    }
    struct Pending {
        lxb_dom_node_t *node = nullptr;
        std::size_t depth = 0;
    };
    std::vector<Pending> stack;
    stack.reserve(std::min<std::size_t>(limits.max_nodes, 4096));
    stack.push_back(Pending{root, 0});
    std::size_t nodes = 0;
    while (!stack.empty()) {
        const Pending current = stack.back();
        stack.pop_back();
        ++nodes;
        if (current.depth > limits.max_depth) {
            return "HTML document exceeds the maximum nesting depth of " + std::to_string(limits.max_depth);
        }
        if (nodes > limits.max_nodes) {
            return "HTML document exceeds the maximum node count of " + std::to_string(limits.max_nodes);
        }
        for (lxb_dom_node_t *child = current.node->first_child; child != nullptr; child = child->next) {
            stack.push_back(Pending{child, current.depth + 1});
        }
    }
    return {};
}

// XHTML page-break markers are commonly written as self-closing spans:
// <span epub:type="pagebreak"/>. The HTML parser ignores the slash on
// non-void elements, so the marker stays open and swallows the text and
// blocks that follow it. Move those children out before anyone inspects
// the tree; the empty marker itself carries no content.
//
// The tree has already passed check_tree_limits(), but this traversal stays
// iterative so the rule does not depend on that call order.
void unwrap_pagebreaks(lxb_dom_node_t *root) {
    if (root == nullptr) {
        return;
    }
    struct Frame {
        lxb_dom_node_t *next = nullptr;
        lxb_dom_node_t *end = nullptr;
    };
    std::vector<Frame> stack;
    stack.push_back(Frame{root->first_child, nullptr});
    while (!stack.empty()) {
        Frame &frame = stack.back();
        if (frame.next == nullptr || frame.next == frame.end) {
            stack.pop_back();
            continue;
        }
        lxb_dom_node_t *child = frame.next;
        frame.next = child->next;
        if (is_pagebreak_marker(child)) {
            lxb_dom_node_t *moved = child->first_child;
            while (child->first_child != nullptr) {
                lxb_dom_node_t *node = child->first_child;
                // insert_before() relinks the destination side only; the
                // node must be unlinked from its current parent first.
                lxb_dom_node_remove(node);
                lxb_dom_node_insert_before(child, node);
            }
            lxb_dom_node_t *resume = frame.next;
            lxb_dom_node_remove(child);
            if (moved != nullptr) {
                // Process only the children that were moved up. The outer
                // frame resumes at the marker's old next sibling.
                stack.push_back(Frame{moved, resume});
            }
            continue;
        }
        if (child->first_child != nullptr) {
            stack.push_back(Frame{child->first_child, nullptr});
        }
    }
}

std::string to_string(const lxb_char_t *data, std::size_t length) {
    if (data == nullptr || length == 0) {
        return {};
    }
    return std::string(reinterpret_cast<const char *>(data), length);
}

lxb_dom_node_t *find_element(lxb_dom_node_t *node, std::string_view tag) {
    if (node == nullptr) {
        return nullptr;
    }
    std::vector<lxb_dom_node_t *> stack;
    stack.push_back(node);
    while (!stack.empty()) {
        lxb_dom_node_t *current = stack.back();
        stack.pop_back();
        if (current->type == LXB_DOM_NODE_TYPE_ELEMENT) {
            std::size_t length = 0;
            const auto *name = lxb_dom_element_local_name(lxb_dom_interface_element(current), &length);
            if (name != nullptr && std::string_view(reinterpret_cast<const char *>(name), length) == tag) {
                return current;
            }
        }
        for (lxb_dom_node_t *child = current->last_child; child != nullptr; child = child->prev) {
            stack.push_back(child);
        }
    }
    return nullptr;
}

} // namespace

HtmlDoc::~HtmlDoc() {
    destroy();
}

HtmlDoc::HtmlDoc(HtmlDoc &&other) noexcept : document_(other.document_) {
    other.document_ = nullptr;
}

HtmlDoc &HtmlDoc::operator=(HtmlDoc &&other) noexcept {
    if (this != &other) {
        destroy();
        document_ = other.document_;
        other.document_ = nullptr;
    }
    return *this;
}

void HtmlDoc::destroy() {
    if (document_ != nullptr) {
        lxb_html_document_destroy(static_cast<lxb_html_document_t *>(document_));
        document_ = nullptr;
    }
}

void HtmlDoc::parse(std::string_view html, const TreeLimits &limits) {
    destroy();
    auto *document = lxb_html_document_create();
    if (document == nullptr) {
        fail("Cannot create HTML document");
    }
    const auto status =
        lxb_html_document_parse(document, reinterpret_cast<const lxb_char_t *>(html.data()), html.size());
    if (status != LXB_STATUS_OK) {
        lxb_html_document_destroy(document);
        fail("Cannot parse HTML document");
    }
    auto *root = lxb_dom_interface_node(document);
    if (const std::string error = check_tree_limits(root, limits); !error.empty()) {
        lxb_html_document_destroy(document);
        throw LimitError(error);
    }
    unwrap_pagebreaks(root);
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
    return std::string(tag_view());
}

std::string_view HtmlDoc::Node::tag_view() const {
    if (!is_element()) {
        return {};
    }
    std::size_t length = 0;
    const auto *name = lxb_dom_element_local_name(lxb_dom_interface_element(as_node(node_)), &length);
    if (name == nullptr || length == 0) {
        return {};
    }
    return std::string_view(reinterpret_cast<const char *>(name), length);
}

std::string HtmlDoc::Node::text() const {
    return std::string(text_view());
}

std::string_view HtmlDoc::Node::text_view() const {
    if (!is_text()) {
        return {};
    }
    const auto *data = lxb_dom_interface_character_data(as_node(node_));
    if (data->data.data == nullptr || data->data.length == 0) {
        return {};
    }
    return std::string_view(reinterpret_cast<const char *>(data->data.data), data->data.length);
}

std::optional<std::string> HtmlDoc::Node::attr(std::string_view name) const {
    const auto view = attr_view(name);
    if (!view.has_value()) {
        return std::nullopt;
    }
    return std::string(*view);
}

std::optional<std::string_view> HtmlDoc::Node::attr_view(std::string_view name) const {
    if (!is_element()) {
        return std::nullopt;
    }
    std::size_t length = 0;
    const auto *value =
        lxb_dom_element_get_attribute(lxb_dom_interface_element(as_node(node_)),
                                      reinterpret_cast<const lxb_char_t *>(name.data()), name.size(), &length);
    if (value == nullptr) {
        return std::nullopt;
    }
    return std::string_view(reinterpret_cast<const char *>(value), length);
}

bool HtmlDoc::Node::has_attr(std::string_view name) const {
    if (!is_element()) {
        return false;
    }
    return lxb_dom_element_has_attribute(lxb_dom_interface_element(as_node(node_)),
                                         reinterpret_cast<const lxb_char_t *>(name.data()), name.size());
}

std::vector<HtmlDoc::Node::Attribute> HtmlDoc::Node::attributes() const {
    std::vector<Attribute> result;
    if (!is_element()) {
        return result;
    }
    auto *element = lxb_dom_interface_element(as_node(node_));
    for (lxb_dom_attr_t *attribute = lxb_dom_element_first_attribute(element); attribute != nullptr;
         attribute = lxb_dom_element_next_attribute(attribute)) {
        std::size_t name_length = 0;
        const auto *name = lxb_dom_attr_qualified_name(attribute, &name_length);
        std::size_t value_length = 0;
        const auto *value = lxb_dom_attr_value(attribute, &value_length);
        result.push_back(Attribute{to_string(name, name_length), to_string(value, value_length)});
    }
    return result;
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
    const auto *text = lxb_dom_node_text_content(as_node(node_), &length);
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
    return Node(lxb_dom_interface_node(static_cast<lxb_html_document_t *>(document_)));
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

} // namespace ce
