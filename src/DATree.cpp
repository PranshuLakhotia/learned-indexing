#include "DATree.h"
#include <algorithm>
#include <cmath>
#include <cstring>

// ===================================================================
// Construction / destruction
// ===================================================================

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

// ===================================================================
// Bulk load: bottom-up construction from sorted data
// ===================================================================

void DATree::bulk_load(const std::vector<uint64_t>& data) {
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
        size_t remaining = n - data_pos;
        size_t remaining_leaves = num_leaves - i;
        size_t count = (remaining + remaining_leaves - 1) / remaining_leaves;
        if ((int)count > leaf_slots_) count = (size_t)leaf_slots_;

        DALeafNode* leaf = new DALeafNode(leaf_slots_);
        leaf->slotuse = (uint16_t)count;

        for (size_t j = 0; j < count; j++) {
            leaf->keys[j] = data[data_pos];
            leaf->values[j] = data_pos;
            data_pos++;
        }

        // Train leaf model and histogram error bounds.
        leaf->model.train(leaf->keys, count);
        leaf->use_model = (leaf->model.max_error <= leaf_slots_ / 4);

        // Contribution 2: reset lazy-retraining counters after bulk load.
        leaf->modifications_since_retrain = 0;
        leaf->stale_max_error = leaf->model.max_error;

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
            size_t child_count = (remaining + remaining_parents - 1) / remaining_parents;
            if ((int)child_count > inner_slots_ + 1)
                child_count = (size_t)(inner_slots_ + 1);

            DAInnerNode* inner = new DAInnerNode(inner_slots_);
            inner->level = current_level;
            inner->slotuse = (uint16_t)(child_count - 1);

            for (size_t s = 0; s < child_count - 1; s++) {
                inner->slotkey[s] = level_max_keys[child_pos + s];
                inner->childid[s] = level_nodes[child_pos + s];
            }
            inner->childid[child_count - 1] = level_nodes[child_pos + child_count - 1];

            inner->model.train(inner->slotkey, inner->slotuse);
            inner->use_model = (inner->model.max_error <= inner_slots_ / 4);

            // Contribution 2: reset lazy-retraining counters.
            inner->modifications_since_retrain = 0;
            inner->stale_max_error = inner->model.max_error;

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

// ===================================================================
// Binary search within a node's key array (fallback)
// ===================================================================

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

// ===================================================================
// Phase 2: ALEX-style exponential search O(log ε)
// 
// Doubles the search radius (1, 2, 4, 8, ...) until it bounds the target,
// then uses binary search within the bounded window. This gives O(log ε)
// correction complexity instead of O(ε) linear scan.
// ===================================================================

static int exponential_search(const uint64_t* keys, int n, int predicted, uint64_t target) {
    if (n == 0) return 0;
    
    predicted = std::max(0, std::min(n - 1, predicted));
    
    // Check if predicted position is exact or close
    if (keys[predicted] == target) return predicted;
    
    int bound = 1;
    int lo, hi;
    
    if (keys[predicted] < target) {
        // Search right: double bound until keys[predicted + bound] >= target
        while (predicted + bound < n && keys[predicted + bound] < target) {
            bound *= 2;
        }
        lo = predicted + (bound / 2);
        hi = std::min(n, predicted + bound + 1);
    } else {
        // Search left: double bound until keys[predicted - bound] <= target
        while (predicted - bound >= 0 && keys[predicted - bound] > target) {
            bound *= 2;
        }
        lo = std::max(0, predicted - bound);
        hi = predicted - (bound / 2) + 1;
    }
    
    // Binary search within [lo, hi) to find first key >= target
    while (lo < hi) {
        int mid = lo + ((hi - lo) >> 1);
        if (keys[mid] < target)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo;
}

int DATree::model_search(const uint64_t* keys, int n, uint64_t target,
                         const LinearModel& model, bool use_model) {
    if (!use_model || n == 0) {
        return binary_search_node(keys, n, target);
    }

    int predicted = model.predict(target);
    predicted = std::max(0, std::min(n - 1, predicted));

    // Phase 2: Use O(log e) exponential search instead of O(e) linear scan
    return exponential_search(keys, n, predicted, target);
}

// ===================================================================
// Lookup (model at inner + leaf, adaptive fallback, speculative
//         prefetch, histogram error bounds)
// ===================================================================

int64_t DATree::lookup(uint64_t key) const {
    if (!root_) return -1;

    DANodeBase* node = root_;

    // Traverse inner nodes.
    while (node->level > 0) {
        DAInnerNode* inner = static_cast<DAInnerNode*>(node);
        int slotuse = inner->slotuse;

        int slot;
        if (inner->use_model && slotuse > 0) {
            int predicted = inner->model.predict(key);
            predicted = std::max(0, std::min((int)slotuse - 1, predicted));

            // Speculative prefetch (Milestone 4).
            __builtin_prefetch(inner->childid[predicted], 0, 3);

            // Phase 5: Use shared exponential_search instead of duplicated inline code
            slot = exponential_search(inner->slotkey, slotuse, predicted, key);
        } else {
            slot = binary_search_node(inner->slotkey, slotuse, key);
        }

        node = inner->childid[slot];
    }

    // At leaf node.
    DALeafNode* leaf = static_cast<DALeafNode*>(node);
    int slotuse = leaf->slotuse;

    int pos = model_search(leaf->keys, slotuse, key, leaf->model, leaf->use_model);

    if (pos < slotuse && leaf->keys[pos] == key) {
        return (int64_t)leaf->values[pos];
    }

    return -1;
}

// ===================================================================
// Memory usage
// ===================================================================

size_t DATree::count_memory(DANodeBase* node) const {
    if (!node) return 0;

    if (node->level > 0) {
        DAInnerNode* inner = static_cast<DAInnerNode*>(node);
        size_t mem = sizeof(DAInnerNode)
                   + inner->max_slots * sizeof(uint64_t)
                   + (inner->max_slots + 1) * sizeof(DANodeBase*);
        for (int i = 0; i <= inner->slotuse; i++) {
            mem += count_memory(inner->childid[i]);
        }
        return mem;
    } else {
        DALeafNode* leaf = static_cast<DALeafNode*>(node);
        return sizeof(DALeafNode)
             + leaf->max_slots * sizeof(uint64_t) * 2;
    }
}

size_t DATree::memory_usage() const {
    return count_memory(root_);
}

// ===================================================================
// Model statistics
// ===================================================================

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

        // Contribution 3: accumulate average histogram bucket error.
        double bucket_sum = 0.0;
        for (int b = 0; b < HistogramErrorBounds::NUM_BUCKETS; b++) {
            bucket_sum += node->model.error_bounds.bucket_errors[b];
        }
        stats.avg_leaf_histogram_error += bucket_sum / HistogramErrorBounds::NUM_BUCKETS;
    }
}

DATreeModelStats DATree::model_stats() const {
    DATreeModelStats stats;
    collect_stats(root_, stats);
    if (stats.inner_nodes_total > 0)
        stats.avg_inner_max_error /= (double)stats.inner_nodes_total;
    if (stats.leaf_nodes_total > 0) {
        stats.avg_leaf_max_error /= (double)stats.leaf_nodes_total;
        stats.avg_leaf_histogram_error /= (double)stats.leaf_nodes_total;
    }
    // Phase 6: Populate retrain stats
    stats.lazy_skipped_retrains = lazy_skipped_retrains_;
    stats.eager_retrains = eager_retrains_;
    return stats;
}

// ===================================================================
// Model retraining helpers
//
// Contribution 2: Two retraining modes:
//   - retrain_*_model()  : unconditional (used after splits/merges)
//   - lazy_retrain_*()   : conditional (used after single inserts/deletes)
//
// Lazy retraining tracks `modifications_since_retrain` and a heuristic
// `stale_max_error`.  The model is retrained only when:
//   (a) stale_max_error exceeds RETRAIN_ERROR_THRESHOLD, or
//   (b) modifications_since_retrain exceeds RETRAIN_MOD_THRESHOLD.
//
// The stale error estimate uses the observation that each single-position
// shift caused by an insert/delete perturbs predictions by at most 1 slot
// for keys near the modification point.  We conservatively add 1 to the
// estimated error per modification.
// ===================================================================

void DATree::retrain_leaf_model(DALeafNode* leaf) {
    leaf->model.train(leaf->keys, leaf->slotuse);
    leaf->use_model = (leaf->model.max_error <= leaf_slots_ / 4);
    leaf->modifications_since_retrain = 0;
    leaf->stale_max_error = leaf->model.max_error;
}

void DATree::retrain_inner_model(DAInnerNode* inner) {
    inner->model.train(inner->slotkey, inner->slotuse);
    inner->use_model = (inner->model.max_error <= inner_slots_ / 4);
    inner->modifications_since_retrain = 0;
    inner->stale_max_error = inner->model.max_error;
}

bool DATree::lazy_retrain_leaf(DALeafNode* leaf) {
    leaf->modifications_since_retrain++;

    // Phase 3: Removed stale_max_error++ inflation - rely on modification count only
    // Check threshold based on modification count.
    if (leaf->modifications_since_retrain >= RETRAIN_MOD_THRESHOLD) {
        retrain_leaf_model(leaf);
        eager_retrains_++; // Phase 6: Count forced retrains
        return true;
    }
    lazy_skipped_retrains_++; // Phase 6: Count skipped
    return false;
}

bool DATree::lazy_retrain_inner(DAInnerNode* inner) {
    inner->modifications_since_retrain++;

    // Phase 3: Removed stale_max_error++ inflation - rely on modification count only
    if (inner->modifications_since_retrain >= RETRAIN_MOD_THRESHOLD) {
        retrain_inner_model(inner);
        eager_retrains_++; // Phase 6: Count forced retrains
        return true;
    }
    lazy_skipped_retrains_++; // Phase 6: Count skipped
    return false;
}

// ===================================================================
// Contribution 1: Distribution-Aware Node Splitting
//
// find_optimal_split_point() searches the middle 50% of the key array
// for the split position that minimizes the combined weighted model
// error of both halves.  For each candidate position p:
//
//   cost(p) = p * error(keys[0..p)) + (n-p) * error(keys[p..n))
//
// This ensures that both children receive key ranges where the linear
// model fits well, rather than blindly splitting at the midpoint.
//
// Complexity: O(n * candidates).  With candidates = n/2 and each error
// computation O(n), the total is O(n^2).  For n <= 256 (typical fan-out)
// this is at most 65536 iterations -- negligible during a split.
//
// For very small nodes (n < 8), the midpoint is returned directly since
// there are too few candidates for meaningful optimisation.
// ===================================================================

int DATree::find_optimal_split_point(const uint64_t* keys, int n) {
    if (n < 8) return n / 2;

    // Search range: [n/4, 3n/4) -- middle 50%.
    int lo = n / 4;
    int hi = (3 * n) / 4;
    if (lo < 2) lo = 2;          // at least 2 keys on each side
    if (hi > n - 2) hi = n - 2;
    if (lo >= hi) return n / 2;  // degenerate

    // Phase 4: Sample 8 evenly-spaced candidates instead of all n/2 candidates.
    // This reduces split cost from O(n^2) to O(n).
    constexpr int NUM_SAMPLES = 8;
    int step = std::max(1, (hi - lo) / NUM_SAMPLES);
    
    double best_cost = 1e18;
    int best_pos = n / 2;

    for (int p = lo; p <= hi; p += step) {
        uint32_t left_err  = LinearModel::compute_error_for_range(keys, (size_t)p);
        uint32_t right_err = LinearModel::compute_error_for_range(keys + p, (size_t)(n - p));

        // Weighted combined cost: weight by partition size so we penalise
        // large partitions with high error more than small ones.
        double cost = (double)p * (double)left_err
                    + (double)(n - p) * (double)right_err;

        if (cost < best_cost) {
            best_cost = cost;
            best_pos = p;
        }
    }

    return best_pos;
}

// ===================================================================
// Leaf node split (uses distribution-aware split point)
// ===================================================================

DALeafNode* DATree::split_leaf(DALeafNode* leaf, uint64_t& separator_key) {
    DALeafNode* new_leaf = new DALeafNode(leaf_slots_);

    int total = leaf->slotuse;

    // Contribution 1: find the optimal split position.
    int left_count = find_optimal_split_point(leaf->keys, total);
    int right_count = total - left_count;

    // Move right portion to new leaf.
    for (int i = 0; i < right_count; i++) {
        new_leaf->keys[i] = leaf->keys[left_count + i];
        new_leaf->values[i] = leaf->values[left_count + i];
    }
    new_leaf->slotuse = (uint16_t)right_count;
    leaf->slotuse = (uint16_t)left_count;

    // Separator key: max of left leaf.
    separator_key = leaf->keys[left_count - 1];

    // Update linked list.
    new_leaf->next_leaf = leaf->next_leaf;
    new_leaf->prev_leaf = leaf;
    if (leaf->next_leaf) leaf->next_leaf->prev_leaf = new_leaf;
    leaf->next_leaf = new_leaf;

    // Full retrain on both halves (they are freshly partitioned).
    retrain_leaf_model(leaf);
    retrain_leaf_model(new_leaf);

    return new_leaf;
}

// ===================================================================
// Inner node split (uses distribution-aware split point)
// ===================================================================

DAInnerNode* DATree::split_inner(DAInnerNode* inner, uint64_t& separator_key) {
    DAInnerNode* new_inner = new DAInnerNode(inner_slots_);
    new_inner->level = inner->level;

    int total_keys = inner->slotuse;

    // Contribution 1: find optimal split among separator keys.
    int mid = find_optimal_split_point(inner->slotkey, total_keys);

    // Separator key at `mid` goes up to the parent.
    separator_key = inner->slotkey[mid];

    // Right node gets keys [mid+1, total_keys) and children [mid+1, total_keys].
    int right_keys = total_keys - mid - 1;
    for (int i = 0; i < right_keys; i++) {
        new_inner->slotkey[i] = inner->slotkey[mid + 1 + i];
        new_inner->childid[i] = inner->childid[mid + 1 + i];
    }
    new_inner->childid[right_keys] = inner->childid[total_keys];
    new_inner->slotuse = (uint16_t)right_keys;

    // Left node keeps keys [0, mid) and children [0, mid].
    inner->slotuse = (uint16_t)mid;

    // Full retrain on both halves.
    retrain_inner_model(inner);
    retrain_inner_model(new_inner);

    return new_inner;
}

// ===================================================================
// Recursive insert
//
// Contribution 2: uses lazy_retrain after single-key insertions.
// Full retrain is reserved for structural changes (splits).
// ===================================================================

DATree::InsertResult DATree::insert_recursive(DANodeBase* node, uint64_t key, uint64_t value) {
    InsertResult result = {false, false, 0, nullptr};

    if (node->level == 0) {
        // --- Leaf node ---
        DALeafNode* leaf = static_cast<DALeafNode*>(node);

        int pos = model_search(leaf->keys, leaf->slotuse, key, leaf->model, leaf->use_model);

        // Duplicate check.
        if (pos < leaf->slotuse && leaf->keys[pos] == key) {
            leaf->values[pos] = value;
            result.was_duplicate = true;
            return result;
        }

        // Shift right and insert.
        for (int i = leaf->slotuse; i > pos; i--) {
            leaf->keys[i] = leaf->keys[i - 1];
            leaf->values[i] = leaf->values[i - 1];
        }
        leaf->keys[pos] = key;
        leaf->values[pos] = value;
        leaf->slotuse++;

        // Contribution 2: lazy retrain -- defer full retrain unless drift
        // exceeds threshold.  If a split follows, split_leaf() does a full
        // retrain anyway, so the lazy path here is never unsafe.
        lazy_retrain_leaf(leaf);

        // Check overflow.
        if (leaf->slotuse > leaf_slots_) {
            uint64_t sep_key;
            DALeafNode* new_leaf = split_leaf(leaf, sep_key);
            result.split_occurred = true;
            result.separator_key = sep_key;
            result.new_node = new_leaf;
        }

        return result;
    }

    // --- Inner node ---
    DAInnerNode* inner = static_cast<DAInnerNode*>(node);
    int slot;
    if (inner->use_model && inner->slotuse > 0) {
        int predicted = inner->model.predict(key);
        predicted = std::max(0, std::min((int)inner->slotuse - 1, predicted));

        // Phase 5: Use shared exponential_search instead of duplicated inline code
        slot = exponential_search(inner->slotkey, inner->slotuse, predicted, key);
    } else {
        slot = binary_search_node(inner->slotkey, inner->slotuse, key);
    }

    InsertResult child_result = insert_recursive(inner->childid[slot], key, value);
    result.was_duplicate = child_result.was_duplicate;

    if (child_result.split_occurred) {
        // Insert new separator key and child pointer.
        for (int i = inner->slotuse; i > slot; i--) {
            inner->slotkey[i] = inner->slotkey[i - 1];
            inner->childid[i + 1] = inner->childid[i];
        }
        inner->slotkey[slot] = child_result.separator_key;
        inner->childid[slot + 1] = child_result.new_node;
        inner->slotuse++;

        // Contribution 2: lazy retrain for inner nodes too.
        lazy_retrain_inner(inner);

        // Check overflow.
        if (inner->slotuse > inner_slots_) {
            uint64_t sep_key;
            DAInnerNode* new_inner = split_inner(inner, sep_key);
            result.split_occurred = true;
            result.separator_key = sep_key;
            result.new_node = new_inner;
        }
    }

    return result;
}

// ===================================================================
// Public insert
// ===================================================================

bool DATree::insert(uint64_t key, uint64_t value) {
    if (!root_) {
        DALeafNode* leaf = new DALeafNode(leaf_slots_);
        leaf->keys[0] = key;
        leaf->values[0] = value;
        leaf->slotuse = 1;
        retrain_leaf_model(leaf);
        root_ = leaf;
        first_leaf_ = leaf;
        num_items_ = 1;
        return true;
    }

    InsertResult result = insert_recursive(root_, key, value);

    if (result.was_duplicate) {
        return false;
    }

    if (result.split_occurred) {
        DAInnerNode* new_root = new DAInnerNode(inner_slots_);
        new_root->level = root_->level + 1;
        new_root->slotkey[0] = result.separator_key;
        new_root->childid[0] = root_;
        new_root->childid[1] = result.new_node;
        new_root->slotuse = 1;
        retrain_inner_model(new_root);
        root_ = new_root;
    }

    num_items_++;
    return true;
}

// ===================================================================
// Handle leaf underflow (borrow or merge)
// ===================================================================

void DATree::handle_leaf_underflow(DALeafNode* leaf, DAInnerNode* parent, int child_idx) {
    if (!parent) return;

    DALeafNode* left_sibling = nullptr;
    DALeafNode* right_sibling = nullptr;

    if (child_idx > 0) {
        left_sibling = static_cast<DALeafNode*>(parent->childid[child_idx - 1]);
    }
    if (child_idx < parent->slotuse) {
        right_sibling = static_cast<DALeafNode*>(parent->childid[child_idx + 1]);
    }

    // Borrow from left sibling.
    if (left_sibling && left_sibling->slotuse > min_leaf_keys()) {
        for (int i = leaf->slotuse; i > 0; i--) {
            leaf->keys[i] = leaf->keys[i - 1];
            leaf->values[i] = leaf->values[i - 1];
        }
        leaf->keys[0] = left_sibling->keys[left_sibling->slotuse - 1];
        leaf->values[0] = left_sibling->values[left_sibling->slotuse - 1];
        leaf->slotuse++;
        left_sibling->slotuse--;

        parent->slotkey[child_idx - 1] = left_sibling->keys[left_sibling->slotuse - 1];

        // Structural change -- full retrain.
        retrain_leaf_model(leaf);
        retrain_leaf_model(left_sibling);
        retrain_inner_model(parent);
        return;
    }

    // Borrow from right sibling.
    if (right_sibling && right_sibling->slotuse > min_leaf_keys()) {
        leaf->keys[leaf->slotuse] = right_sibling->keys[0];
        leaf->values[leaf->slotuse] = right_sibling->values[0];
        leaf->slotuse++;

        for (int i = 0; i < right_sibling->slotuse - 1; i++) {
            right_sibling->keys[i] = right_sibling->keys[i + 1];
            right_sibling->values[i] = right_sibling->values[i + 1];
        }
        right_sibling->slotuse--;

        parent->slotkey[child_idx] = leaf->keys[leaf->slotuse - 1];

        retrain_leaf_model(leaf);
        retrain_leaf_model(right_sibling);
        retrain_inner_model(parent);
        return;
    }

    // Merge with left sibling.
    if (left_sibling) {
        for (int i = 0; i < leaf->slotuse; i++) {
            left_sibling->keys[left_sibling->slotuse + i] = leaf->keys[i];
            left_sibling->values[left_sibling->slotuse + i] = leaf->values[i];
        }
        left_sibling->slotuse += leaf->slotuse;

        left_sibling->next_leaf = leaf->next_leaf;
        if (leaf->next_leaf) leaf->next_leaf->prev_leaf = left_sibling;

        for (int i = child_idx - 1; i < parent->slotuse - 1; i++) {
            parent->slotkey[i] = parent->slotkey[i + 1];
            parent->childid[i + 1] = parent->childid[i + 2];
        }
        parent->slotuse--;

        retrain_leaf_model(left_sibling);
        retrain_inner_model(parent);

        delete leaf;
        return;
    }

    // Merge with right sibling.
    if (right_sibling) {
        for (int i = 0; i < right_sibling->slotuse; i++) {
            leaf->keys[leaf->slotuse + i] = right_sibling->keys[i];
            leaf->values[leaf->slotuse + i] = right_sibling->values[i];
        }
        leaf->slotuse += right_sibling->slotuse;

        leaf->next_leaf = right_sibling->next_leaf;
        if (right_sibling->next_leaf) right_sibling->next_leaf->prev_leaf = leaf;

        for (int i = child_idx; i < parent->slotuse - 1; i++) {
            parent->slotkey[i] = parent->slotkey[i + 1];
            parent->childid[i + 1] = parent->childid[i + 2];
        }
        parent->slotuse--;

        retrain_leaf_model(leaf);
        retrain_inner_model(parent);

        delete right_sibling;
    }
}

// ===================================================================
// Handle inner node underflow
// ===================================================================

void DATree::handle_inner_underflow(DAInnerNode* node, DAInnerNode* parent, int child_idx) {
    if (!parent) return;

    DAInnerNode* left_sibling = nullptr;
    DAInnerNode* right_sibling = nullptr;

    if (child_idx > 0) {
        left_sibling = static_cast<DAInnerNode*>(parent->childid[child_idx - 1]);
    }
    if (child_idx < parent->slotuse) {
        right_sibling = static_cast<DAInnerNode*>(parent->childid[child_idx + 1]);
    }

    // Borrow from left.
    if (left_sibling && left_sibling->slotuse > min_inner_keys()) {
        for (int i = node->slotuse; i > 0; i--) {
            node->slotkey[i] = node->slotkey[i - 1];
            node->childid[i + 1] = node->childid[i];
        }
        node->childid[1] = node->childid[0];

        node->slotkey[0] = parent->slotkey[child_idx - 1];
        node->childid[0] = left_sibling->childid[left_sibling->slotuse];
        node->slotuse++;

        parent->slotkey[child_idx - 1] = left_sibling->slotkey[left_sibling->slotuse - 1];
        left_sibling->slotuse--;

        retrain_inner_model(node);
        retrain_inner_model(left_sibling);
        retrain_inner_model(parent);
        return;
    }

    // Borrow from right.
    if (right_sibling && right_sibling->slotuse > min_inner_keys()) {
        node->slotkey[node->slotuse] = parent->slotkey[child_idx];
        node->childid[node->slotuse + 1] = right_sibling->childid[0];
        node->slotuse++;

        parent->slotkey[child_idx] = right_sibling->slotkey[0];

        for (int i = 0; i < right_sibling->slotuse - 1; i++) {
            right_sibling->slotkey[i] = right_sibling->slotkey[i + 1];
            right_sibling->childid[i] = right_sibling->childid[i + 1];
        }
        right_sibling->childid[right_sibling->slotuse - 1] = right_sibling->childid[right_sibling->slotuse];
        right_sibling->slotuse--;

        retrain_inner_model(node);
        retrain_inner_model(right_sibling);
        retrain_inner_model(parent);
        return;
    }

    // Merge with left.
    if (left_sibling) {
        left_sibling->slotkey[left_sibling->slotuse] = parent->slotkey[child_idx - 1];
        left_sibling->slotuse++;

        for (int i = 0; i < node->slotuse; i++) {
            left_sibling->slotkey[left_sibling->slotuse + i] = node->slotkey[i];
            left_sibling->childid[left_sibling->slotuse + i] = node->childid[i];
        }
        left_sibling->childid[left_sibling->slotuse + node->slotuse] = node->childid[node->slotuse];
        left_sibling->slotuse += node->slotuse;

        for (int i = child_idx - 1; i < parent->slotuse - 1; i++) {
            parent->slotkey[i] = parent->slotkey[i + 1];
            parent->childid[i + 1] = parent->childid[i + 2];
        }
        parent->slotuse--;

        retrain_inner_model(left_sibling);
        retrain_inner_model(parent);

        delete node;
        return;
    }

    // Merge with right.
    if (right_sibling) {
        node->slotkey[node->slotuse] = parent->slotkey[child_idx];
        node->slotuse++;

        for (int i = 0; i < right_sibling->slotuse; i++) {
            node->slotkey[node->slotuse + i] = right_sibling->slotkey[i];
            node->childid[node->slotuse + i] = right_sibling->childid[i];
        }
        node->childid[node->slotuse + right_sibling->slotuse] = right_sibling->childid[right_sibling->slotuse];
        node->slotuse += right_sibling->slotuse;

        for (int i = child_idx; i < parent->slotuse - 1; i++) {
            parent->slotkey[i] = parent->slotkey[i + 1];
            parent->childid[i + 1] = parent->childid[i + 2];
        }
        parent->slotuse--;

        retrain_inner_model(node);
        retrain_inner_model(parent);

        delete right_sibling;
    }
}

// ===================================================================
// Recursive remove
//
// Contribution 2: uses lazy_retrain after single-key deletions.
// ===================================================================

DATree::RemoveResult DATree::remove_recursive(DANodeBase* node, uint64_t key,
                                               DAInnerNode* parent, int child_idx) {
    RemoveResult result = {false, false};

    if (node->level == 0) {
        DALeafNode* leaf = static_cast<DALeafNode*>(node);

        int pos = model_search(leaf->keys, leaf->slotuse, key, leaf->model, leaf->use_model);

        if (pos >= leaf->slotuse || leaf->keys[pos] != key) {
            return result;
        }

        result.found = true;

        // Remove by shifting left.
        for (int i = pos; i < leaf->slotuse - 1; i++) {
            leaf->keys[i] = leaf->keys[i + 1];
            leaf->values[i] = leaf->values[i + 1];
        }
        leaf->slotuse--;

        // Contribution 2: lazy retrain after delete.
        if (leaf->slotuse > 0) {
            lazy_retrain_leaf(leaf);
        }

        if (parent && leaf->slotuse < min_leaf_keys()) {
            result.underflow = true;
        }

        return result;
    }

    // Inner node.
    DAInnerNode* inner = static_cast<DAInnerNode*>(node);
    int slot;
    if (inner->use_model && inner->slotuse > 0) {
        int predicted = inner->model.predict(key);
        predicted = std::max(0, std::min((int)inner->slotuse - 1, predicted));

        // Phase 5: Use shared exponential_search instead of duplicated inline code
        slot = exponential_search(inner->slotkey, inner->slotuse, predicted, key);
    } else {
        slot = binary_search_node(inner->slotkey, inner->slotuse, key);
    }

    RemoveResult child_result = remove_recursive(inner->childid[slot], key, inner, slot);

    if (!child_result.found) {
        return child_result;
    }

    result.found = true;

    if (child_result.underflow) {
        if (inner->childid[slot]->level == 0) {
            handle_leaf_underflow(static_cast<DALeafNode*>(inner->childid[slot]), inner, slot);
        } else {
            handle_inner_underflow(static_cast<DAInnerNode*>(inner->childid[slot]), inner, slot);
        }
    }

    if (parent && inner->slotuse < min_inner_keys()) {
        result.underflow = true;
    }

    return result;
}

// ===================================================================
// Public remove
// ===================================================================

bool DATree::remove(uint64_t key) {
    if (!root_) return false;

    RemoveResult result = remove_recursive(root_, key, nullptr, 0);

    if (!result.found) return false;

    num_items_--;

    if (root_->level > 0) {
        DAInnerNode* root_inner = static_cast<DAInnerNode*>(root_);
        if (root_inner->slotuse == 0) {
            DANodeBase* new_root = root_inner->childid[0];
            root_inner->childid[0] = nullptr;
            delete root_inner;
            root_ = new_root;
        }
    } else if (root_->slotuse == 0) {
        delete static_cast<DALeafNode*>(root_);
        root_ = nullptr;
        first_leaf_ = nullptr;
    }

    return true;
}
