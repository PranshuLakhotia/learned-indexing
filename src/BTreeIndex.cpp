#include "BTreeIndex.h"

void BTreeIndex::bulk_load(const std::vector<uint64_t>& data) {
    //Prepare a vector of pairs for bulk loading (Required by TLX)
    std::vector<std::pair<uint64_t, uint64_t>> pairs;
    pairs.reserve(data.size());

    for(size_t i = 0; i < data.size(); i++) {
        pairs.push_back({data[i], (uint64_t)i});
    }

    tree.bulk_load(pairs.begin(), pairs.end());
}

int64_t BTreeIndex::lookup(uint64_t key) const {
    auto it = tree.find(key);
    return (it != tree.end()) ? it->second : -1;
}

bool BTreeIndex::insert(uint64_t key, uint64_t value) {
    auto result = tree.insert({key, value});
    return result.second; // true if inserted, false if key already existed
}

bool BTreeIndex::remove(uint64_t key) {
    return tree.erase(key) > 0;
}