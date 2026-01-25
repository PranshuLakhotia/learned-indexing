#include "BinarySearch.h"
#include <algorithm>

namespace Indexing {
    int64_t binary_search_lookup(const std::vector<uint64_t>& data, uint64_t key) {
        auto it = std::lower_bound(data.begin(), data.end(), key);

        if(it != data.end() && *it == key) {
            return std::distance(data.begin(), it);
        }

        return -1;
    } 
}

