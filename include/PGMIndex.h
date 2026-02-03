#pragma once
#include <vector>
#include <cstdint>
#include <algorithm>
#include "../third_party/pgm-index/include/pgm/pgm_index.hpp"

class PGMIndexWrapper {
    // PGM-Index with epsilon=64 (same as DA-Tree default fan-out for fair comparison)
    pgm::PGMIndex<uint64_t, 64> index;
    const std::vector<uint64_t>* data_ptr;

public:
    PGMIndexWrapper() : data_ptr(nullptr) {}

    void bulk_load(const std::vector<uint64_t>& data) {
        data_ptr = &data;
        index = pgm::PGMIndex<uint64_t, 64>(data);
    }

    int64_t lookup(uint64_t key) const {
        if (!data_ptr || data_ptr->empty()) return -1;
        
        auto range = index.search(key);
        auto lo = data_ptr->begin() + range.lo;
        auto hi = data_ptr->begin() + range.hi;
        auto it = std::lower_bound(lo, hi, key);
        
        if (it != data_ptr->end() && *it == key) {
            return std::distance(data_ptr->begin(), it);
        }
        return -1;
    }

    size_t size_in_bytes() const {
        return index.size_in_bytes();
    }

    size_t segments_count() const {
        return index.segments_count();
    }

    size_t height() const {
        return index.height();
    }
};
