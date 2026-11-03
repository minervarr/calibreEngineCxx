#include "ce/error.hpp"

namespace ce {

void fail(const std::string& message) {
    throw Error(message);
}

}  // namespace ce
