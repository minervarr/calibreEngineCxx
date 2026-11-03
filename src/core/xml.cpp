#include "ce/xml.hpp"

#include <algorithm>
#include <cctype>

#include "ce/error.hpp"

namespace ce {

void XmlDoc::load(std::string_view data, const std::string& source_name) {
    doc_.reset();
    const auto result = doc_.load_buffer(data.data(), data.size(),
                                         pugi::parse_default | pugi::parse_ws_pcdata | pugi::parse_comments,
                                         pugi::encoding_auto);
    if (!result) {
        fail("Cannot parse XML '" + source_name + "': " + result.description());
    }
}

std::string local_name(std::string_view qualified) {
    const auto pos = qualified.find(':');
    if (pos == std::string_view::npos) {
        return std::string(qualified);
    }
    return std::string(qualified.substr(pos + 1));
}

std::string attr_value(const pugi::xml_node& node, const char* name) {
    const auto attr = node.attribute(name);
    if (!attr) {
        return {};
    }
    return attr.value();
}

std::string text_value(const pugi::xml_node& node) {
    return node.child_value();
}

std::string trim(std::string text) {
    const auto is_space = [](unsigned char c) { return std::isspace(c) != 0; };
    text.erase(text.begin(), std::find_if_not(text.begin(), text.end(), is_space));
    text.erase(std::find_if_not(text.rbegin(), text.rend(), is_space).base(), text.end());
    return text;
}

pugi::xml_node child_local(const pugi::xml_node& parent, std::string_view name) {
    for (const auto& child : parent.children()) {
        if (child.type() == pugi::node_element && local_name(child.name()) == name) {
            return child;
        }
    }
    return {};
}

std::vector<pugi::xml_node> children_local(const pugi::xml_node& parent, std::string_view name) {
    std::vector<pugi::xml_node> result;
    for (const auto& child : parent.children()) {
        if (child.type() == pugi::node_element && local_name(child.name()) == name) {
            result.push_back(child);
        }
    }
    return result;
}

std::vector<pugi::xml_node> descendants_local(const pugi::xml_node& parent, std::string_view name) {
    std::vector<pugi::xml_node> result;
    for (const auto& child : parent.children()) {
        if (child.type() != pugi::node_element) {
            continue;
        }
        if (local_name(child.name()) == name) {
            result.push_back(child);
        }
        auto nested = descendants_local(child, name);
        result.insert(result.end(), nested.begin(), nested.end());
    }
    return result;
}

}  // namespace ce
