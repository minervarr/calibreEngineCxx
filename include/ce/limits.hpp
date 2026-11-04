#pragma once

#include <cstddef>

namespace ce {

// Hard bounds applied immediately after parsing untrusted HTML or XML. They
// keep every downstream recursive traversal inside a small, predictable stack
// budget and reject pathological documents before rendering starts.
struct TreeLimits {
    std::size_t max_depth = 512;
    std::size_t max_nodes = 500000;
};

} // namespace ce
