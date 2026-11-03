#include "ce/log.hpp"

#include <cmath>
#include <iostream>

namespace ce {

void Log::error(const std::string& message) const {
    std::cerr << "ERROR: " << message << '\n';
}

void Log::warn(const std::string& message) const {
    if (verbosity_ >= static_cast<int>(LogLevel::Warn)) {
        std::cerr << "WARNING: " << message << '\n';
    }
}

void Log::info(const std::string& message) const {
    if (verbosity_ >= static_cast<int>(LogLevel::Info)) {
        std::cout << message << '\n';
    }
}

void Log::debug(const std::string& message) const {
    if (verbosity_ >= static_cast<int>(LogLevel::Debug)) {
        std::cout << "DEBUG: " << message << '\n';
    }
}

void Log::trace(const std::string& message) const {
    if (verbosity_ >= static_cast<int>(LogLevel::Trace)) {
        std::cout << "TRACE: " << message << '\n';
    }
}

void Log::progress(double fraction, const std::string& message) const {
    if (verbosity_ < 0) {
        return;
    }
    if (std::isnan(fraction)) {
        fraction = 0.0;
    }
    if (fraction < 0.0) {
        fraction = 0.0;
    }
    if (fraction > 1.0) {
        fraction = 1.0;
    }
    const int percent = static_cast<int>(fraction * 100.0);
    std::cout << percent << "% " << message << '\n';
}

}  // namespace ce
