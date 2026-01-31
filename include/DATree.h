#pragma once
#include <cstdint>
#include <cstddef>
#include <vector>
#include "LinearModel.h"

// Model statistics for reporting
struct DATreeModelStats {
    size_t inner_nodes_total = 0;
    size_t inner_nodes_with_model = 0;
    size_t leaf_nodes_total = 0;
    size_t leaf_nodes_with_model = 0;
    double avg_inner_max_error = 0.0;
    double avg_leaf_max_error = 0.0;
};

// Default fan-out parameters (Milestone 5 will sweep these)
static const int DA_DEFAULT_LEAF_SLOTS = 64;
static const int DA_DEFAULT_INNER_SLOTS = 64;

// Forward declarations
struct DANodeBase;
struct DAInnerNode;
struct DALeafNode;

// Base node
struct DANodeBase {
    uint16_t level;     // 0 = leaf
    uint16_t slotuse;   // number of used key slots
    bool use_model;     // Milestone 3: adaptive fallback flag
    LinearModel model;

    DANodeBase() : level(0), slotuse(0), use_model(false) {}
};

// Inner node: keys + child pointers + model
struct DAInnerNode : public DANodeBase {
    uint64_t* slotkey;      // [max_slots] separator keys
    DANodeBase** childid;   // [max_slots+1] child pointers
    int max_slots;

    DAInnerNode(int slots) : max_slots(slots) {
        slotkey = new uint64_t[slots];
        childid = new DANodeBase*[slots + 1];
        for (int i = 0; i <= slots; i++) childid[i] = nullptr;
    }

    ~DAInnerNode() {
        delete[] slotkey;
        delete[] childid;
    }
};

// Leaf node: key-value pairs + linked list + model
struct DALeafNode : public DANodeBase {
    uint64_t* keys;         // [max_slots]
    uint64_t* values;       // [max_slots] (array indices)
    DALeafNode* next_leaf;
    DALeafNode* prev_leaf;
    int max_slots;

    DALeafNode(int slots) : max_slots(slots), next_leaf(nullptr), prev_leaf(nullptr) {
        keys = new uint64_t[slots];
        values = new uint64_t[slots];
        level = 0;
    }

    ~DALeafNode() {
        delete[] keys;
        delete[] values;
    }
};

class DATree {
public:
    DATree();
    DATree(int leaf_slots, int inner_slots);
    ~DATree();

    void bulk_load(const std::vector<uint64_t>& data);
    int64_t lookup(uint64_t key) const;
    size_t memory_usage() const;
    DATreeModelStats model_stats() const;

private:
    DANodeBase* root_;
    DALeafNode* first_leaf_;
    size_t num_items_;
    int leaf_slots_;
    int inner_slots_;

    // Cleanup
    void destroy(DANodeBase* node);

    // Model-guided search within a node's key array.
    // Returns the index of the first key >= target.
    static int model_search(const uint64_t* keys, int n, uint64_t target,
                            const LinearModel& model, bool use_model);

    // Binary search fallback within a key array.
    static int binary_search_node(const uint64_t* keys, int n, uint64_t target);

    // Recursive helpers for stats/memory
    void collect_stats(DANodeBase* node, DATreeModelStats& stats) const;
    size_t count_memory(DANodeBase* node) const;
};
