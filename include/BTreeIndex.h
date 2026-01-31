#pragma once
#include <vector>
#include <cstdint>
#include <../third_party/tlx/container/btree_map.hpp>

class BTreeIndex {
    //Map: Key (timestamp) -> value (array index)
    tlx::btree_map<uint64_t, uint64_t> tree;
public:
    void bulk_load(const std::vector<uint64_t>& data);
    int64_t lookup(uint64_t key) const;
    
    // Dynamic operations
    bool insert(uint64_t key, uint64_t value);
    bool remove(uint64_t key);
    size_t size() const { return tree.size(); }
};