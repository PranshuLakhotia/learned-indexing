#pragma once
#include "../third_party/alex/src/core/alex.h"
#include <algorithm>
#include <cstdint>
#include <vector>

class AlexIndex {
  // ALEX with uint64 keys and uint64 payloads
  alex::Alex<uint64_t, uint64_t> index;
  const std::vector<uint64_t> *data_ptr;

public:
  AlexIndex() : data_ptr(nullptr) {}

  void bulk_load(const std::vector<uint64_t> &data) {
    data_ptr = &data;

    // ALEX bulk load requires pairs
    std::vector<std::pair<uint64_t, uint64_t>> values;
    values.reserve(data.size());
    for (size_t i = 0; i < data.size(); i++) {
      values.push_back({data[i], i}); // key, payload
    }

    // Sort explicitly required by ALEX bulk_load for best
    // performance/correctness
    std::sort(values.begin(), values.end());

    index.bulk_load(values.data(), (int)values.size());
  }

  int64_t lookup(uint64_t key) {
    auto it = index.find(key);
    if (it != index.end()) {
      // Verify exact match
      if (it.key() == key)
        return it.payload();
    }
    return -1;
  }

  size_t memory_usage() const {
    // ALEX provides model_size() (bytes) + data_size() (bytes)
    return index.model_size() + index.data_size();
  }

  void insert(uint64_t key, uint64_t payload) { index.insert(key, payload); }

  void remove(uint64_t key) { index.erase(key); }

  size_t size() const {
    // ALEX doesn't track size directly in all versions, but we can iterate or
    // rely on stats if available. Looking at alex.h, stats_.num_keys tracks
    // keys.
    return index.stats_.num_keys;
  }

  // Additional stats if needed
  size_t stats() const { return index.model_size(); }
};
