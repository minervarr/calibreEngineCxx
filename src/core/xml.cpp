#include "ce/xml.hpp"

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>
#include <vector>

#include "ce/error.hpp"

namespace ce {

namespace {

std::string_view local_name_view(std::string_view qualified) {
    const auto pos = qualified.find(':');
    return pos == std::string_view::npos ? qualified : qualified.substr(pos + 1);
}

std::string_view node_name_view(const pugi::xml_node &node) {
    const char *name = node.name();
    return name != nullptr ? std::string_view(name) : std::string_view{};
}

// Bounds the tree before any recursive consumer runs. Returns an empty string
// on success; otherwise a message naming the source and the exceeded limit.
std::string check_tree_limits(const pugi::xml_node &root, const TreeLimits &limits, const std::string &source_name) {
    if (!root) {
        return {};
    }
    struct Pending {
        pugi::xml_node node;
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
            return "XML document '" + source_name + "' exceeds the maximum nesting depth of " +
                   std::to_string(limits.max_depth);
        }
        if (nodes > limits.max_nodes) {
            return "XML document '" + source_name + "' exceeds the maximum node count of " +
                   std::to_string(limits.max_nodes);
        }
        for (pugi::xml_node child = current.node.first_child(); child; child = child.next_sibling()) {
            stack.push_back(Pending{child, current.depth + 1});
        }
    }
    return {};
}

} // namespace

void XmlDoc::load(std::string_view data, const std::string &source_name, const TreeLimits &limits) {
    doc_.reset();
    const auto result =
        doc_.load_buffer(data.data(), data.size(), pugi::parse_default | pugi::parse_ws_pcdata | pugi::parse_comments,
                         pugi::encoding_auto);
    if (!result) {
        fail("Cannot parse XML '" + source_name + "': " + result.description());
    }
    if (const std::string error = check_tree_limits(doc_.document_element(), limits, source_name); !error.empty()) {
        doc_.reset();
        throw LimitError(error);
    }
}

std::string local_name(std::string_view qualified) {
    return std::string(local_name_view(qualified));
}

std::string attr_value(const pugi::xml_node &node, const char *name) {
    const auto attr = node.attribute(name);
    if (!attr) {
        return {};
    }
    return attr.value();
}

std::string text_value(const pugi::xml_node &node) {
    return node.child_value();
}

std::string trim(std::string text) {
    const auto is_space = [](unsigned char c) { return std::isspace(c) != 0; };
    text.erase(text.begin(), std::find_if_not(text.begin(), text.end(), is_space));
    text.erase(std::find_if_not(text.rbegin(), text.rend(), is_space).base(), text.end());
    return text;
}

pugi::xml_node child_local(const pugi::xml_node &parent, std::string_view name) {
    for (const auto &child : parent.children()) {
        if (child.type() == pugi::node_element && local_name_view(node_name_view(child)) == name) {
            return child;
        }
    }
    return {};
}

std::vector<pugi::xml_node> children_local(const pugi::xml_node &parent, std::string_view name) {
    std::vector<pugi::xml_node> result;
    for (const auto &child : parent.children()) {
        if (child.type() == pugi::node_element && local_name_view(node_name_view(child)) == name) {
            result.push_back(child);
        }
    }
    return result;
}

std::vector<pugi::xml_node> descendants_local(const pugi::xml_node &parent, std::string_view name) {
    std::vector<pugi::xml_node> result;
    std::vector<pugi::xml_node> stack;
    for (pugi::xml_node child = parent.last_child(); child; child = child.previous_sibling()) {
        stack.push_back(child);
    }
    while (!stack.empty()) {
        const pugi::xml_node current = stack.back();
        stack.pop_back();
        if (current.type() != pugi::node_element) {
            continue;
        }
        if (local_name_view(node_name_view(current)) == name) {
            result.push_back(current);
        }
        for (pugi::xml_node child = current.last_child(); child; child = child.previous_sibling()) {
            stack.push_back(child);
        }
    }
    return result;
}

} // namespace ce
