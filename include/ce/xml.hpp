#pragma once

#include <string>
#include <string_view>
#include <vector>

#include <pugixml.hpp>

#include "ce/limits.hpp"

namespace ce {

class XmlDoc {
  public:
    XmlDoc() = default;
    void load(std::string_view data, const std::string &source_name, const TreeLimits &limits = {});
    [[nodiscard]] pugi::xml_node root() const {
        return doc_.document_element();
    }
    [[nodiscard]] const pugi::xml_document &document() const {
        return doc_;
    }

  private:
    pugi::xml_document doc_;
};

[[nodiscard]] std::string local_name(std::string_view qualified);
[[nodiscard]] std::string attr_value(const pugi::xml_node &node, const char *name);
[[nodiscard]] std::string text_value(const pugi::xml_node &node);
[[nodiscard]] std::string trim(std::string text);

// Finds the first direct child whose local name matches.
[[nodiscard]] pugi::xml_node child_local(const pugi::xml_node &parent, std::string_view name);
[[nodiscard]] std::vector<pugi::xml_node> children_local(const pugi::xml_node &parent, std::string_view name);
[[nodiscard]] std::vector<pugi::xml_node> descendants_local(const pugi::xml_node &parent, std::string_view name);

} // namespace ce
