#pragma once

#include <stdexcept>
#include <string>

namespace ce {

class Error : public std::runtime_error {
  public:
    explicit Error(const std::string &message) : std::runtime_error(message) {}
};

// A hard resource limit was exceeded while reading untrusted input. Callers
// that normally recover from a malformed document must let this escape.
class LimitError : public Error {
  public:
    explicit LimitError(const std::string &message) : Error(message) {}
};

[[noreturn]] void fail(const std::string &message);

} // namespace ce
