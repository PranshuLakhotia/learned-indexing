#include "DATree.h"
#include <algorithm>
#include <cmath>
#include <cstring>

DATree::DATree()
    : root_(nullptr), first_leaf_(nullptr), num_items_(0),
      leaf_slots_(DA_DEFAULT_LEAF_SLOTS), inner_slots_(DA_DEFAULT_INNER_SLOTS) {}

DATree::DATree(int leaf_slots, int inner_slots)
    : root_(nullptr), first_leaf_(nullptr), num_items_(0),
      leaf_slots_(leaf_slots), inner_slots_(inner_slots) {}

DATree::~DATree() {
    destroy(root_);
    root_ = nullptr;
    first_leaf_ = nullptr;
}

void DATree::destroy(DANodeBase* node) {
    if (!node) return;
    if (node->level > 0) {
        DAInnerNode* inner = static_cast<DAInnerNode*>(node);
        for (int i = 0; i <= inner->slotuse; i++) {
            destroy(inner->childid[i]);
        }
        delete inner;
    } else {
        delete static_cast<DALeafNode*>(node);
    }
}

// ------------------------------------------------------------------
// Bulk load: bottom-up construction from sorted data
// ------------------------------------------------------------------
void DATree::bulk_load(const std::vector<uint64_t>& data) {
    // Clean up any existing tree
    destroy(root_);
    root_ = nullptr;
    first_leaf_ = nullptr;
    num_items_ = data.size();

    if (data.empty()) return;

    size_t n = data.size();

    // --- Phase 1: Create leaf nodes ---
    size_t num_leaves = (n + leaf_slots_ - 1) / leaf_slots_;
    std::vector<DANodeBase*> level_nodes(num_leaves);
    std::vector<uint64_t> level_max_keys(num_leaves);

    size_t data_pos = 0;
    DALeafNode* prev = nullptr;

    for (size_t i = 0; i < num_leaves; i++) {
        // Distribute evenly: ceil(remaining / remaining_leaves)
        size_t remaining = n - data_pos;
        size_t remaining_leaves = num_leaves - i;
        size_t count = (remaining + remaining_leaves - 1) / remaining_leaves;
        if ((int)count > leaf_slots_) count = (size_t)leaf_slots_;

        DALeafNode* leaf = new DALeafNode(leaf_slots_);
        leaf->slotuse = (uint16_t)count;

        for (size_t j = 0; j < count; j++) {
            leaf->keys[j] = data[data_pos];
            leaf->values[j] = data_pos; // array index
            data_pos++;
        }

        // Train leaf model (Milestone 2)
        leaf->model.train(leaf->keys, count);

        // Adaptive fallback (Milestone 3): use model if error is small enough
        leaf->use_model = (leaf->model.max_error <= leaf_slots_ / 4);

        // Link leaves
        leaf->prev_leaf = prev;
        if (prev) prev->next_leaf = leaf;
        if (i == 0) first_leaf_ = leaf;
        prev = leaf;

        level_nodes[i] = leaf;
        level_max_keys[i] = leaf->keys[count - 1];
    }

    // --- Phase 2+: Build inner levels bottom-up ---
    uint16_t current_level = 1;
    size_t num_children = num_leaves;

    while (num_children > 1) {
        size_t num_parents = (num_children + inner_slots_) / (inner_slots_ + 1);
        if (num_parents == 0) num_parents = 1;

        std::vector<DANodeBase*> parent_nodes(num_parents);
        std::vector<uint64_t> parent_max_keys(num_parents);

        size_t child_pos = 0;

        for (size_t i = 0; i < num_parents; i++) {
            size_t remaining = num_children - child_pos;
            size_t remaining_parents = num_parents - i;
            // Each parent gets ceil(remaining / remaining_parents) children
            size_t child_count = (remaining + remaining_parents - 1) / remaining_parents;
            if ((int)child_count > inner_slots_ + 1) child_count = (size_t)(inner_slots_ + 1);

            DAInnerNode* inner = new DAInnerNode(inner_slots_);
            inner->level = current_level;
            // slotuse = number of keys = child_count - 1
            inner->slotuse = (uint16_t)(child_count - 1);

            // Fill keys and child pointers
            for (size_t s = 0; s < child_count - 1; s++) {
                inner->slotkey[s] = level_max_keys[child_pos + s];
                inner->childid[s] = level_nodes[child_pos + s];
            }
            // Last child pointer
            inner->childid[child_count - 1] = level_nodes[child_pos + child_count - 1];

            // Train inner node model (Milestone 1)
            inner->model.train(inner->slotkey, inner->slotuse);

            // Adaptive fallback (Milestone 3)
            inner->use_model = (inner->model.max_error <= inner_slots_ / 4);

            parent_nodes[i] = inner;
            parent_max_keys[i] = level_max_keys[child_pos + child_count - 1];

            child_pos += child_count;
        }

        level_nodes = std::move(parent_nodes);
        level_max_keys = std::move(parent_max_keys);
        num_children = num_parents;
        current_level++;
    }

    root_ = level_nodes[0];
}

// ------------------------------------------------------------------
// Binary search within a node's key array
// ------------------------------------------------------------------
int DATree::binary_search_node(const uint64_t* keys, int n, uint64_t target) {
    int lo = 0, hi = n;
    while (lo < hi) {
        int mid = (lo + hi) >> 1;
        if (keys[mid] < target)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo;
}

// ------------------------------------------------------------------
// Model-guided search (Milestones 1-3)
// ------------------------------------------------------------------
int DATree::model_search(const uint64_t* keys, int n, uint64_t target,
                         const LinearModel& model, bool use_model) {
    if (!use_model || n == 0) {
        return binary_search_node(keys, n, target);
    }

    int predicted = model.predict(target);
    // Clamp to valid range
    predicted = std::max(0, std::min(n - 1, predicted));

    int lo = std::max(0, predicted - (int)model.max_error);
    int hi = std::min(n, predicted + (int)model.max_error + 1);

    // Exponential search outward from predicted position
    if (keys[predicted] < target) {
        // Search right
        int pos = predicted + 1;
        while (pos < hi && keys[pos] < target) pos++;
        return pos;
    } else if (predicted > 0 && keys[predicted - 1] >= target) {
        // Search left
        int pos = predicted - 1;
        while (pos > lo && keys[pos - 1] >= target) pos--;
        return pos;
    } else {
        return predicted;
    }
}

// ------------------------------------------------------------------
// Lookup (Milestones 1-4: model at inner + leaf, adaptive, prefetch)
// ------------------------------------------------------------------
int64_t DATree::lookup(uint64_t key) const {
    if (!root_) return -1;

    DANodeBase* node = root_;

    // Traverse inner nodes
    while (node->level > 0) {
        DAInnerNode* inner = static_cast<DAInnerNode*>(node);
        int slotuse = inner->slotuse;

        // Model-guided slot finding
        int slot;
        if (inner->use_model && slotuse > 0) {
            int predicted = inner->model.predict(key);
            predicted = std::max(0, std::min((int)slotuse - 1, predicted));

            // Milestone 4: Speculative prefetch of the predicted child
            __builtin_prefetch(inner->childid[predicted], 0, 3);

            // Correction search within bounded error
            int lo = std::max(0, predicted - (int)inner->model.max_error);
            int hi = std::min((int)slotuse, predicted + (int)inner->model.max_error + 1);

            // Find first key >= target within [lo, hi)
            slot = lo;
            while (slot < hi && inner->slotkey[slot] < key) slot++;
            // If we went past the bounded range, key goes to the last child
            if (slot >= hi && hi < slotuse) {
                // Fall back to continuing scan or use binary search on remainder
                while (slot < slotuse && inner->slotkey[slot] < key) slot++;
            }
        } else {
            // Binary search fallback
            slot = binary_search_node(inner->slotkey, slotuse, key);
        }

        node = inner->childid[slot];
    }

    // At leaf node
    DALeafNode* leaf = static_cast<DALeafNode*>(node);
    int slotuse = leaf->slotuse;

    // Model-guided search at leaf (Milestone 2)
    int pos = model_search(leaf->keys, slotuse, key, leaf->model, leaf->use_model);

    if (pos < slotuse && leaf->keys[pos] == key) {
        return (int64_t)leaf->values[pos];
    }

    return -1;
}

// ------------------------------------------------------------------
// Memory usage
// ------------------------------------------------------------------
size_t DATree::count_memory(DANodeBase* node) const {
    if (!node) return 0;

    if (node->level > 0) {
        DAInnerNode* inner = static_cast<DAInnerNode*>(node);
        size_t mem = sizeof(DAInnerNode)
                   + inner->max_slots * sizeof(uint64_t)          // slotkey
                   + (inner->max_slots + 1) * sizeof(DANodeBase*); // childid
        for (int i = 0; i <= inner->slotuse; i++) {
            mem += count_memory(inner->childid[i]);
        }
        return mem;
    } else {
        DALeafNode* leaf = static_cast<DALeafNode*>(node);
        return sizeof(DALeafNode)
             + leaf->max_slots * sizeof(uint64_t) * 2; // keys + values
    }
}

size_t DATree::memory_usage() const {
    return count_memory(root_);
}

// ------------------------------------------------------------------
// Model statistics (Milestone 3 reporting)
// ------------------------------------------------------------------
void DATree::collect_stats(DANodeBase* node, DATreeModelStats& stats) const {
    if (!node) return;

    if (node->level > 0) {
        DAInnerNode* inner = static_cast<DAInnerNode*>(node);
        stats.inner_nodes_total++;
        if (inner->use_model) stats.inner_nodes_with_model++;
        stats.avg_inner_max_error += inner->model.max_error;

        for (int i = 0; i <= inner->slotuse; i++) {
            collect_stats(inner->childid[i], stats);
        }
    } else {
        stats.leaf_nodes_total++;
        if (node->use_model) stats.leaf_nodes_with_model++;
        stats.avg_leaf_max_error += node->model.max_error;
    }
}

DATreeModelStats DATree::model_stats() const {
    DATreeModelStats stats;
    collect_stats(root_, stats);
    if (stats.inner_nodes_total > 0)
        stats.avg_inner_max_error /= (double)stats.inner_nodes_total;
    if (stats.leaf_nodes_total > 0)
        stats.avg_leaf_max_error /= (double)stats.leaf_nodes_total;
    return stats;
}
