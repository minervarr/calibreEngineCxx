#pragma once

#include <cstdint>
#include <string>

namespace ce {

enum class LogLevel : std::uint8_t { Error = 0, Warn = 1, Info = 2, Debug = 3, Trace = 4 };

class Log {
  public:
    explicit Log(int verbosity = 0) : verbosity_(verbosity) {}

    void error(const std::string &message) const;
    void warn(const std::string &message) const;
    void info(const std::string &message) const;
    void debug(const std::string &message) const;
    void trace(const std::string &message) const;

    void progress(double fraction, const std::string &message) const;

    [[nodiscard]] int verbosity() const {
        return verbosity_;
    }

  private:
    int verbosity_;
};

} // namespace ce
