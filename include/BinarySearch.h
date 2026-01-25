#pragma once
#include <vector>
#include <cstdint>

namespace Indexing {
    //Returns the index(value) of the element(key), or -1 if not found.
    int64_t binary_search_lookup(const std::vector<uint64_t>& data, uint64_t key);
}