#include "ce/options.hpp"

#include <algorithm>
#include <charconv>
#include <sstream>

#include "ce/error.hpp"

namespace ce {

namespace {

std::string type_name(OptionType type) {
    switch (type) {
    case OptionType::Bool:
        return "boolean";
    case OptionType::Integer:
        return "integer";
    case OptionType::Number:
        return "number";
    case OptionType::String:
        return "string";
    case OptionType::Enum:
        return "choice";
    }
    return "value";
}

std::string default_text(const OptionValue &value) {
    if (std::holds_alternative<bool>(value)) {
        return std::get<bool>(value) ? "true" : "false";
    }
    if (std::holds_alternative<std::int64_t>(value)) {
        return std::to_string(std::get<std::int64_t>(value));
    }
    if (std::holds_alternative<double>(value)) {
        std::ostringstream out;
        out << std::get<double>(value);
        return out.str();
    }
    return std::get<std::string>(value);
}

OptionValue parse_value(const OptionSpec &spec, const std::string &raw) {
    switch (spec.type) {
    case OptionType::Bool: {
        if (raw == "true" || raw == "1" || raw == "yes" || raw == "on") {
            return true;
        }
        if (raw == "false" || raw == "0" || raw == "no" || raw == "off") {
            return false;
        }
        fail("Invalid boolean value for --" + spec.name + ": " + raw);
    }
    case OptionType::Integer: {
        std::int64_t value = 0;
        const auto *begin = raw.data();
        const auto *end = begin + raw.size();
        const auto result = std::from_chars(begin, end, value);
        if (result.ec != std::errc() || result.ptr != end) {
            fail("Invalid integer value for --" + spec.name + ": " + raw);
        }
        return value;
    }
    case OptionType::Number: {
        double value = 0.0;
        const auto *begin = raw.data();
        const auto *end = begin + raw.size();
        const auto result = std::from_chars(begin, end, value);
        if (result.ec != std::errc() || result.ptr != end) {
            fail("Invalid number value for --" + spec.name + ": " + raw);
        }
        return value;
    }
    case OptionType::String:
        return raw;
    case OptionType::Enum:
        if (!spec.choices.empty() && std::find(spec.choices.begin(), spec.choices.end(), raw) == spec.choices.end()) {
            std::string allowed;
            for (const auto &choice : spec.choices) {
                if (!allowed.empty()) {
                    allowed += ", ";
                }
                allowed += choice;
            }
            fail("Invalid value for --" + spec.name + ": " + raw + " (expected one of: " + allowed + ")");
        }
        return raw;
    }
    fail("Unknown option type");
}

} // namespace

void OptionRegistry::add(OptionSpec spec) {
    if (spec.name.empty()) {
        fail("Option with empty name");
    }
    if (find(spec.name) != nullptr) {
        fail("Duplicate option: " + spec.name);
    }
    specs_.push_back(std::move(spec));
}

const OptionSpec *OptionRegistry::find(const std::string &name) const {
    for (const auto &spec : specs_) {
        if (spec.name == name) {
            return &spec;
        }
    }
    return nullptr;
}

std::vector<std::string> OptionRegistry::parse(int argc, const char *const *argv,
                                               std::map<std::string, OptionValue> &values,
                                               std::set<std::string> *explicit_names) const {
    values.clear();
    if (explicit_names != nullptr) {
        explicit_names->clear();
    }
    for (const auto &spec : specs_) {
        values[spec.name] = spec.default_value;
    }

    std::vector<std::string> positional;
    bool end_of_options = false;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (end_of_options) {
            positional.push_back(std::move(arg));
            continue;
        }
        if (arg == "--") {
            end_of_options = true;
            continue;
        }
        if (arg.size() >= 2 && arg[0] == '-' && arg[1] == '-') {
            std::string body = arg.substr(2);
            std::string name;
            std::optional<std::string> inline_value;
            const auto eq = body.find('=');
            if (eq != std::string::npos) {
                name = body.substr(0, eq);
                inline_value = body.substr(eq + 1);
            } else {
                name = body;
            }

            bool negated = false;
            const OptionSpec *spec = find(name);
            if (spec == nullptr && name.rfind("no-", 0) == 0) {
                spec = find(name.substr(3));
                negated = spec != nullptr && spec->type == OptionType::Bool;
            }
            if (spec == nullptr) {
                fail("Unknown option: --" + name + " (try --help)");
            }
            if (explicit_names != nullptr) {
                explicit_names->insert(spec->name);
            }

            if (spec->type == OptionType::Bool) {
                if (negated) {
                    values[spec->name] = false;
                } else if (inline_value.has_value()) {
                    values[spec->name] = parse_value(*spec, *inline_value);
                } else {
                    values[spec->name] = true;
                }
                continue;
            }

            if (spec->name == "verbose" && !inline_value.has_value()) {
                auto &value = values[spec->name];
                const auto current = std::holds_alternative<std::int64_t>(value) ? std::get<std::int64_t>(value) : 0;
                value = current + 1;
                continue;
            }

            std::string raw;
            if (inline_value.has_value()) {
                raw = *inline_value;
            } else {
                if (i + 1 >= argc) {
                    fail("Option --" + name + " requires a " + type_name(spec->type));
                }
                raw = argv[++i];
            }
            values[spec->name] = parse_value(*spec, raw);
            continue;
        }
        if (arg.size() >= 2 && arg[0] == '-' && arg != "-") {
            if (arg == "-h") {
                if (const auto *spec = find("help")) {
                    values[spec->name] = true;
                    if (explicit_names != nullptr) {
                        explicit_names->insert(spec->name);
                    }
                }
                continue;
            }
            if (arg == "-v") {
                auto &value = values["verbose"];
                const auto current = std::holds_alternative<std::int64_t>(value) ? std::get<std::int64_t>(value) : 0;
                value = current + 1;
                if (explicit_names != nullptr) {
                    explicit_names->insert("verbose");
                }
                continue;
            }
            if (arg.size() > 2 && arg[0] == '-' && arg[1] == 'v') {
                bool all_v = true;
                for (std::size_t j = 1; j < arg.size(); ++j) {
                    if (arg[j] != 'v') {
                        all_v = false;
                        break;
                    }
                }
                if (all_v) {
                    auto &value = values["verbose"];
                    const auto current =
                        std::holds_alternative<std::int64_t>(value) ? std::get<std::int64_t>(value) : 0;
                    value = current + static_cast<std::int64_t>(arg.size() - 1);
                    if (explicit_names != nullptr) {
                        explicit_names->insert("verbose");
                    }
                    continue;
                }
            }
            // Support -x=value and -xVALUE.
            const char short_name = arg[1];
            const OptionSpec *spec = nullptr;
            for (const auto &item : specs_) {
                if (item.short_name == short_name) {
                    spec = &item;
                    break;
                }
            }
            if (spec == nullptr) {
                fail(std::string("Unknown option: -") + short_name + " (try --help)");
            }
            if (explicit_names != nullptr) {
                explicit_names->insert(spec->name);
            }
            if (spec->type == OptionType::Bool) {
                values[spec->name] = true;
                continue;
            }
            std::string raw;
            if (arg.size() > 2) {
                raw = arg.substr(arg[1] == '=' ? 3 : 2);
                if (!raw.empty() && raw[0] == '=') {
                    raw.erase(0, 1);
                }
            } else {
                if (i + 1 >= argc) {
                    fail("Option -" + std::string(1, short_name) + " requires a " + type_name(spec->type));
                }
                raw = argv[++i];
            }
            values[spec->name] = parse_value(*spec, raw);
            continue;
        }
        positional.push_back(std::move(arg));
    }

    return positional;
}

std::string OptionRegistry::help(const std::string &usage) const {
    std::ostringstream out;
    out << usage << "\n\n";
    std::string current_group;
    std::vector<const OptionSpec *> ordered;
    ordered.reserve(specs_.size());
    for (const auto &spec : specs_) {
        ordered.push_back(&spec);
    }
    std::sort(ordered.begin(), ordered.end(), [](const OptionSpec *a, const OptionSpec *b) {
        if (a->group != b->group) {
            return a->group < b->group;
        }
        return a->name < b->name;
    });
    for (const auto *spec : ordered) {
        if (spec->group != current_group) {
            current_group = spec->group;
            out << current_group << ":\n";
        }
        out << "  ";
        if (spec->short_name != '\0') {
            out << '-' << spec->short_name << ", ";
        } else {
            out << "    ";
        }
        out << "--" << spec->name;
        if (spec->type != OptionType::Bool) {
            std::string placeholder = spec->name;
            std::replace(placeholder.begin(), placeholder.end(), '_', '-');
            out << " <" << placeholder << ">";
        }
        out << "\n      " << spec->help;
        if (!spec->choices.empty()) {
            out << " Choices: ";
            for (std::size_t i = 0; i < spec->choices.size(); ++i) {
                if (i != 0) {
                    out << ", ";
                }
                out << spec->choices[i];
            }
        }
        if (spec->default_value.valueless_by_exception()) {
            // unreachable
        } else if (!std::holds_alternative<std::string>(spec->default_value) ||
                   !std::get<std::string>(spec->default_value).empty()) {
            out << " Default: " << default_text(spec->default_value);
        }
        out << "\n\n";
    }
    return out.str();
}

bool value_as_bool(const std::map<std::string, OptionValue> &values, const std::string &name, bool fallback) {
    const auto it = values.find(name);
    if (it == values.end()) {
        return fallback;
    }
    if (const auto *value = std::get_if<bool>(&it->second)) {
        return *value;
    }
    if (const auto *value = std::get_if<std::int64_t>(&it->second)) {
        return *value != 0;
    }
    if (const auto *value = std::get_if<std::string>(&it->second)) {
        return *value == "true" || *value == "1" || *value == "yes" || *value == "on";
    }
    return fallback;
}

std::string value_as_string(const std::map<std::string, OptionValue> &values, const std::string &name,
                            const std::string &fallback) {
    const auto it = values.find(name);
    if (it == values.end()) {
        return fallback;
    }
    if (const auto *value = std::get_if<std::string>(&it->second)) {
        return *value;
    }
    if (const auto *value = std::get_if<std::int64_t>(&it->second)) {
        return std::to_string(*value);
    }
    if (const auto *value = std::get_if<double>(&it->second)) {
        std::ostringstream out;
        out << *value;
        return out.str();
    }
    if (const auto *value = std::get_if<bool>(&it->second)) {
        return *value ? "true" : "false";
    }
    return fallback;
}

} // namespace ce
