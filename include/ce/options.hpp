#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <variant>
#include <vector>

namespace ce {

enum class OptionType : std::uint8_t { Bool, Integer, Number, String, Enum };

using OptionValue = std::variant<bool, std::int64_t, double, std::string>;

struct OptionSpec {
    std::string name;
    char short_name = '\0';
    OptionType type = OptionType::String;
    OptionValue default_value;
    std::vector<std::string> choices;
    std::string help;
    std::string group = "OPTIONS";
};

class OptionRegistry {
  public:
    void add(OptionSpec spec);

    [[nodiscard]] const OptionSpec *find(const std::string &name) const;
    [[nodiscard]] const std::vector<OptionSpec> &specs() const {
        return specs_;
    }

    // Parses argv[1..]. Positional arguments are returned in order. Throws
    // ce::Error for unknown options, missing values and invalid choices.
    [[nodiscard]] std::vector<std::string> parse(int argc, const char *const *argv,
                                                 std::map<std::string, OptionValue> &values,
                                                 std::set<std::string> *explicit_names = nullptr) const;

    [[nodiscard]] std::string help(const std::string &usage) const;

  private:
    std::vector<OptionSpec> specs_;
};

[[nodiscard]] bool value_as_bool(const std::map<std::string, OptionValue> &values, const std::string &name,
                                 bool fallback);
[[nodiscard]] std::string value_as_string(const std::map<std::string, OptionValue> &values, const std::string &name,
                                          const std::string &fallback);

} // namespace ce
