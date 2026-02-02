#pragma once
#include <cstdint>
#include <cstddef>
#include <vector>
#include "LinearModel.h"

// ---------------------------------------------------------------------------
// Model statistics for reporting.
// Extended with lazy-retraining counters (Contribution 2) and histogram
// error-bound statistics (Contribution 3).
// ---------------------------------------------------------------------------
struct DATreeModelStats {
    size_t inner_nodes_total = 0;
    size_t inner_nodes_with_model = 0;
    size_t leaf_nodes_total = 0;
    size_t leaf_nodes_with_model = 0;
    double avg_inner_max_error = 0.0;
    double avg_leaf_max_error = 0.0;

    // Contribution 2: lazy-retraining statistics
    size_t lazy_skipped_retrains = 0;   // total retrains avoided
    size_t eager_retrains = 0;          // total forced retrains

    // Contribution 3: histogram error-bound statistics
    double avg_leaf_histogram_error = 0.0;  // avg of per-bucket mean errors
};

// Default fan-out parameters (Milestone 5 will sweep these)
static const int DA_DEFAULT_LEAF_SLOTS = 64;
static const int DA_DEFAULT_INNER_SLOTS = 64;

// ---------------------------------------------------------------------------
// Contribution 2: Lazy-retraining configuration.
//
// Instead of retraining the node model on every insert/delete, we track
// the number of modifications and an estimated current error.  Retraining
// is deferred until the estimated error exceeds RETRAIN_ERROR_THRESHOLD
// or the modification count exceeds RETRAIN_MOD_THRESHOLD.
//
// Rationale: each retrain is O(fan_out) work.  For write-heavy workloads
// with small per-insert error drift, most retrains are unnecessary.
// ---------------------------------------------------------------------------
static const uint8_t  RETRAIN_ERROR_THRESHOLD = 64;  // Phase 3: increased from 32 for less eager retraining
static const uint16_t RETRAIN_MOD_THRESHOLD   = 32;  // Phase 3: increased from 8 (half node capacity)

// Forward declarations
struct DANodeBase;
struct DAInnerNode;
struct DALeafNode;

// ---------------------------------------------------------------------------
// Base node.  All nodes carry a linear model plus the lazy-retraining
// bookkeeping fields added by Contribution 2.
// ---------------------------------------------------------------------------
struct DANodeBase {
    uint16_t level;     // 0 = leaf
    uint16_t slotuse;   // number of used key slots
    bool use_model;     // Milestone 3: adaptive fallback flag
    LinearModel model;

    // Contribution 2: lazy-retraining state.
    uint16_t modifications_since_retrain = 0;
    uint8_t  stale_max_error = 0;   // estimated current max_error without retraining

    DANodeBase() : level(0), slotuse(0), use_model(false) {}
};

// ---------------------------------------------------------------------------
// Inner node: separator keys + child pointers + model
// ---------------------------------------------------------------------------
struct DAInnerNode : public DANodeBase {
    uint64_t* slotkey;      // [max_slots + 1] (overflow slot for split)
    DANodeBase** childid;   // [max_slots + 2]
    int max_slots;

    DAInnerNode(int slots) : max_slots(slots) {
        slotkey = new uint64_t[slots + 1];
        childid = new DANodeBase*[slots + 2];
        for (int i = 0; i <= slots + 1; i++) childid[i] = nullptr;
    }

    ~DAInnerNode() {
        delete[] slotkey;
        delete[] childid;
    }
};

// ---------------------------------------------------------------------------
// Leaf node: key-value pairs + doubly-linked list + model
// ---------------------------------------------------------------------------
struct DALeafNode : public DANodeBase {
    uint64_t* keys;         // [max_slots + 1]
    uint64_t* values;       // [max_slots + 1]
    DALeafNode* next_leaf;
    DALeafNode* prev_leaf;
    int max_slots;

    DALeafNode(int slots) : max_slots(slots), next_leaf(nullptr), prev_leaf(nullptr) {
        keys = new uint64_t[slots + 1];
        values = new uint64_t[slots + 1];
        level = 0;
    }

    ~DALeafNode() {
        delete[] keys;
        delete[] values;
    }
};

// ---------------------------------------------------------------------------
// DATree class
// ---------------------------------------------------------------------------
class DATree {
public:
    DATree();
    DATree(int leaf_slots, int inner_slots);
    ~DATree();

    void bulk_load(const std::vector<uint64_t>& data);
    int64_t lookup(uint64_t key) const;

    // Dynamic operations
    bool insert(uint64_t key, uint64_t value);
    bool remove(uint64_t key);
    size_t size() const { return num_items_; }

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

    // -----------------------------------------------------------------------
    // Search helpers
    // -----------------------------------------------------------------------

    // Model-guided search within a node's key array.
    // Returns the index of the first key >= target.
    static int model_search(const uint64_t* keys, int n, uint64_t target,
                            const LinearModel& model, bool use_model);

    // Binary search fallback within a key array.
    static int binary_search_node(const uint64_t* keys, int n, uint64_t target);

    // -----------------------------------------------------------------------
    // Statistics / memory
    // -----------------------------------------------------------------------
    void collect_stats(DANodeBase* node, DATreeModelStats& stats) const;
    size_t count_memory(DANodeBase* node) const;

    // -----------------------------------------------------------------------
    // Insert helpers
    // -----------------------------------------------------------------------
    struct InsertResult {
        bool split_occurred;
        bool was_duplicate;
        uint64_t separator_key;
        DANodeBase* new_node;
    };

    InsertResult insert_recursive(DANodeBase* node, uint64_t key, uint64_t value);

    // -----------------------------------------------------------------------
    // Contribution 1: Distribution-aware splitting.
    //
    // find_optimal_split_point() evaluates candidate positions in the middle
    // 50% of the key array and returns the one that minimizes the combined
    // weighted model error of both resulting halves.  Falls back to the
    // midpoint when the node is too small for meaningful optimisation.
    // -----------------------------------------------------------------------
    static int find_optimal_split_point(const uint64_t* keys, int n);

    DALeafNode* split_leaf(DALeafNode* leaf, uint64_t& separator_key);
    DAInnerNode* split_inner(DAInnerNode* inner, uint64_t& separator_key);

    // -----------------------------------------------------------------------
    // Contribution 2: Lazy model retraining.
    //
    // retrain_leaf_model / retrain_inner_model  -- unconditional retrain.
    // lazy_retrain_leaf  / lazy_retrain_inner   -- retrain only when the
    //     estimated error exceeds the threshold or too many modifications
    //     have accumulated.  Returns true if a retrain actually occurred.
    // -----------------------------------------------------------------------
    void retrain_leaf_model(DALeafNode* leaf);
    void retrain_inner_model(DAInnerNode* inner);
    bool lazy_retrain_leaf(DALeafNode* leaf);
    bool lazy_retrain_inner(DAInnerNode* inner);

    // -----------------------------------------------------------------------
    // Delete helpers
    // -----------------------------------------------------------------------
    struct RemoveResult {
        bool found;
        bool underflow;
    };

    RemoveResult remove_recursive(DANodeBase* node, uint64_t key,
                                   DAInnerNode* parent, int child_idx);
    void handle_leaf_underflow(DALeafNode* leaf, DAInnerNode* parent, int child_idx);
    void handle_inner_underflow(DAInnerNode* node, DAInnerNode* parent, int child_idx);
    int min_leaf_keys() const { return leaf_slots_ / 2; }
    int min_inner_keys() const { return inner_slots_ / 2; }

    // Phase 6: Stats counters
    mutable size_t lazy_skipped_retrains_ = 0;
    mutable size_t eager_retrains_ = 0;
};
