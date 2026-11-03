#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ce {

class HtmlDoc {
  public:
    HtmlDoc() = default;
    ~HtmlDoc();
    HtmlDoc(const HtmlDoc &) = delete;
    HtmlDoc &operator=(const HtmlDoc &) = delete;
    HtmlDoc(HtmlDoc &&other) noexcept;
    HtmlDoc &operator=(HtmlDoc &&other) noexcept;

    void parse(std::string_view html);
    [[nodiscard]] bool valid() const {
        return document_ != nullptr;
    }

    class Node {
      public:
        Node() = default;
        explicit Node(void *node) : node_(node) {}

        [[nodiscard]] bool valid() const {
            return node_ != nullptr;
        }
        [[nodiscard]] bool is_element() const;
        [[nodiscard]] bool is_text() const;
        [[nodiscard]] std::string tag() const;
        [[nodiscard]] std::string text() const;
        [[nodiscard]] std::optional<std::string> attr(std::string_view name) const;
        [[nodiscard]] bool has_attr(std::string_view name) const;
        [[nodiscard]] Node first_child() const;
        [[nodiscard]] Node next_sibling() const;
        [[nodiscard]] Node parent() const;
        [[nodiscard]] std::string text_content() const;
        [[nodiscard]] Node find_first(std::string_view tag_name) const;
        [[nodiscard]] void *raw() const {
            return node_;
        }

      private:
        void *node_ = nullptr;
    };

    [[nodiscard]] Node document_node() const;
    [[nodiscard]] Node body() const;
    [[nodiscard]] Node html() const;

  private:
    void destroy();

    void *document_ = nullptr;
};

} // namespace ce
