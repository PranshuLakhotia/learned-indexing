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

    // Use bounded search with safety margin, but extend to full range if needed
    // This ensures correctness even if model error exceeds recorded max_error
    int err = std::max((int)model.max_error, 1);  // At least 1 to handle edge cases
    int lo = std::max(0, predicted - err);
    int hi = std::min(n, predicted + err + 1);

    // Search from predicted position
    if (keys[predicted] < target) {
        // Search right within bounds first
        int pos = predicted + 1;
        while (pos < hi && keys[pos] < target) pos++;
        // If we hit the bound and haven't found it, extend search to end
        if (pos == hi && hi < n) {
            while (pos < n && keys[pos] < target) pos++;
        }
        return pos;
    } else if (predicted > 0 && keys[predicted - 1] >= target) {
        // Search left within bounds first
        int pos = predicted - 1;
        while (pos > lo && keys[pos - 1] >= target) pos--;
        // If we hit the bound, extend search to beginning
        if (pos == lo && lo > 0) {
            while (pos > 0 && keys[pos - 1] >= target) pos--;
        }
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

// ------------------------------------------------------------------
// Model retraining helpers
// ------------------------------------------------------------------
void DATree::retrain_leaf_model(DALeafNode* leaf) {
    leaf->model.train(leaf->keys, leaf->slotuse);
    leaf->use_model = (leaf->model.max_error <= leaf_slots_ / 4);
}

void DATree::retrain_inner_model(DAInnerNode* inner) {
    inner->model.train(inner->slotkey, inner->slotuse);
    inner->use_model = (inner->model.max_error <= inner_slots_ / 4);
}

// ------------------------------------------------------------------
// Leaf node split
// ------------------------------------------------------------------
DALeafNode* DATree::split_leaf(DALeafNode* leaf, uint64_t& separator_key) {
    DALeafNode* new_leaf = new DALeafNode(leaf_slots_);
    
    int total = leaf->slotuse;
    int left_count = total / 2;
    int right_count = total - left_count;
    
    // Move right half to new leaf
    for (int i = 0; i < right_count; i++) {
        new_leaf->keys[i] = leaf->keys[left_count + i];
        new_leaf->values[i] = leaf->values[left_count + i];
    }
    new_leaf->slotuse = (uint16_t)right_count;
    leaf->slotuse = (uint16_t)left_count;
    
    // Separator key is the max of left leaf (last key in left)
    separator_key = leaf->keys[left_count - 1];
    
    // Update linked list
    new_leaf->next_leaf = leaf->next_leaf;
    new_leaf->prev_leaf = leaf;
    if (leaf->next_leaf) leaf->next_leaf->prev_leaf = new_leaf;
    leaf->next_leaf = new_leaf;
    
    // Retrain models on both leaves
    retrain_leaf_model(leaf);
    retrain_leaf_model(new_leaf);
    
    return new_leaf;
}

// ------------------------------------------------------------------
// Inner node split
// ------------------------------------------------------------------
DAInnerNode* DATree::split_inner(DAInnerNode* inner, uint64_t& separator_key) {
    DAInnerNode* new_inner = new DAInnerNode(inner_slots_);
    new_inner->level = inner->level;
    
    int total_keys = inner->slotuse;
    int mid = total_keys / 2;
    
    // Separator key goes up to parent
    separator_key = inner->slotkey[mid];
    
    // Right node gets keys [mid+1, total_keys) and children [mid+1, total_keys]
    int right_keys = total_keys - mid - 1;
    for (int i = 0; i < right_keys; i++) {
        new_inner->slotkey[i] = inner->slotkey[mid + 1 + i];
        new_inner->childid[i] = inner->childid[mid + 1 + i];
    }
    new_inner->childid[right_keys] = inner->childid[total_keys];
    new_inner->slotuse = (uint16_t)right_keys;
    
    // Left node keeps keys [0, mid) and children [0, mid]
    inner->slotuse = (uint16_t)mid;
    
    // Retrain models on both inner nodes
    retrain_inner_model(inner);
    retrain_inner_model(new_inner);
    
    return new_inner;
}

// ------------------------------------------------------------------
// Recursive insert
// ------------------------------------------------------------------
DATree::InsertResult DATree::insert_recursive(DANodeBase* node, uint64_t key, uint64_t value) {
    InsertResult result = {false, false, 0, nullptr};
    
    if (node->level == 0) {
        // Leaf node
        DALeafNode* leaf = static_cast<DALeafNode*>(node);
        
        // Find insert position using model-guided search
        int pos = model_search(leaf->keys, leaf->slotuse, key, leaf->model, leaf->use_model);
        
        // Check for duplicate key
        if (pos < leaf->slotuse && leaf->keys[pos] == key) {
            // Key already exists, update value
            leaf->values[pos] = value;
            result.was_duplicate = true;
            return result;
        }
        
        // Shift keys and values right to make room
        for (int i = leaf->slotuse; i > pos; i--) {
            leaf->keys[i] = leaf->keys[i - 1];
            leaf->values[i] = leaf->values[i - 1];
        }
        
        // Insert new key-value
        leaf->keys[pos] = key;
        leaf->values[pos] = value;
        leaf->slotuse++;
        
        // Retrain model after insertion
        retrain_leaf_model(leaf);
        
        // Check if split is needed
        if (leaf->slotuse > leaf_slots_) {
            uint64_t sep_key;
            DALeafNode* new_leaf = split_leaf(leaf, sep_key);
            result.split_occurred = true;
            result.separator_key = sep_key;
            result.new_node = new_leaf;
        }
        
        return result;
    }
    
    // Inner node - find correct child
    DAInnerNode* inner = static_cast<DAInnerNode*>(node);
    int slot;
    if (inner->use_model && inner->slotuse > 0) {
        int predicted = inner->model.predict(key);
        predicted = std::max(0, std::min((int)inner->slotuse - 1, predicted));
        
        int lo = std::max(0, predicted - (int)inner->model.max_error);
        int hi = std::min((int)inner->slotuse, predicted + (int)inner->model.max_error + 1);
        
        slot = lo;
        while (slot < hi && inner->slotkey[slot] < key) slot++;
        if (slot >= hi && hi < inner->slotuse) {
            while (slot < inner->slotuse && inner->slotkey[slot] < key) slot++;
        }
    } else {
        slot = binary_search_node(inner->slotkey, inner->slotuse, key);
    }
    
    // Recurse into child
    InsertResult child_result = insert_recursive(inner->childid[slot], key, value);
    
    // Propagate duplicate flag
    result.was_duplicate = child_result.was_duplicate;
    
    // Handle child split
    if (child_result.split_occurred) {
        // Insert separator key and new child pointer
        for (int i = inner->slotuse; i > slot; i--) {
            inner->slotkey[i] = inner->slotkey[i - 1];
            inner->childid[i + 1] = inner->childid[i];
        }
        inner->slotkey[slot] = child_result.separator_key;
        inner->childid[slot + 1] = child_result.new_node;
        inner->slotuse++;
        
        // Retrain model after insertion
        retrain_inner_model(inner);
        
        // Check if this inner node needs to split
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

// ------------------------------------------------------------------
// Public insert
// ------------------------------------------------------------------
bool DATree::insert(uint64_t key, uint64_t value) {
    if (!root_) {
        // Create first leaf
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
        // Key already existed, value was updated but no new key inserted
        return false;
    }
    
    if (result.split_occurred) {
        // Root was split, create new root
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

// ------------------------------------------------------------------
// Handle leaf underflow (borrow or merge)
// ------------------------------------------------------------------
void DATree::handle_leaf_underflow(DALeafNode* leaf, DAInnerNode* parent, int child_idx) {
    if (!parent) return; // Root leaf doesn't underflow
    
    DALeafNode* left_sibling = nullptr;
    DALeafNode* right_sibling = nullptr;
    
    if (child_idx > 0) {
        left_sibling = static_cast<DALeafNode*>(parent->childid[child_idx - 1]);
    }
    if (child_idx < parent->slotuse) {
        right_sibling = static_cast<DALeafNode*>(parent->childid[child_idx + 1]);
    }
    
    // Try to borrow from left sibling
    if (left_sibling && left_sibling->slotuse > min_leaf_keys()) {
        // Move last key from left sibling to beginning of leaf
        for (int i = leaf->slotuse; i > 0; i--) {
            leaf->keys[i] = leaf->keys[i - 1];
            leaf->values[i] = leaf->values[i - 1];
        }
        leaf->keys[0] = left_sibling->keys[left_sibling->slotuse - 1];
        leaf->values[0] = left_sibling->values[left_sibling->slotuse - 1];
        leaf->slotuse++;
        left_sibling->slotuse--;
        
        // Update parent separator key
        parent->slotkey[child_idx - 1] = left_sibling->keys[left_sibling->slotuse - 1];
        
        retrain_leaf_model(leaf);
        retrain_leaf_model(left_sibling);
        retrain_inner_model(parent);
        return;
    }
    
    // Try to borrow from right sibling
    if (right_sibling && right_sibling->slotuse > min_leaf_keys()) {
        // Move first key from right sibling to end of leaf
        leaf->keys[leaf->slotuse] = right_sibling->keys[0];
        leaf->values[leaf->slotuse] = right_sibling->values[0];
        leaf->slotuse++;
        
        for (int i = 0; i < right_sibling->slotuse - 1; i++) {
            right_sibling->keys[i] = right_sibling->keys[i + 1];
            right_sibling->values[i] = right_sibling->values[i + 1];
        }
        right_sibling->slotuse--;
        
        // Update parent separator key
        parent->slotkey[child_idx] = leaf->keys[leaf->slotuse - 1];
        
        retrain_leaf_model(leaf);
        retrain_leaf_model(right_sibling);
        retrain_inner_model(parent);
        return;
    }
    
    // Merge with left sibling
    if (left_sibling) {
        // Move all keys from leaf to left sibling
        for (int i = 0; i < leaf->slotuse; i++) {
            left_sibling->keys[left_sibling->slotuse + i] = leaf->keys[i];
            left_sibling->values[left_sibling->slotuse + i] = leaf->values[i];
        }
        left_sibling->slotuse += leaf->slotuse;
        
        // Update linked list
        left_sibling->next_leaf = leaf->next_leaf;
        if (leaf->next_leaf) leaf->next_leaf->prev_leaf = left_sibling;
        
        // Remove separator and child pointer from parent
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
    
    // Merge with right sibling
    if (right_sibling) {
        // Move all keys from right sibling to leaf
        for (int i = 0; i < right_sibling->slotuse; i++) {
            leaf->keys[leaf->slotuse + i] = right_sibling->keys[i];
            leaf->values[leaf->slotuse + i] = right_sibling->values[i];
        }
        leaf->slotuse += right_sibling->slotuse;
        
        // Update linked list
        leaf->next_leaf = right_sibling->next_leaf;
        if (right_sibling->next_leaf) right_sibling->next_leaf->prev_leaf = leaf;
        
        // Remove separator and child pointer from parent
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

// ------------------------------------------------------------------
// Handle inner node underflow
// ------------------------------------------------------------------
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
    
    // Try to borrow from left sibling
    if (left_sibling && left_sibling->slotuse > min_inner_keys()) {
        // Move parent separator down, left sibling's last key up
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
    
    // Try to borrow from right sibling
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
    
    // Merge with left sibling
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
    
    // Merge with right sibling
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

// ------------------------------------------------------------------
// Recursive remove
// ------------------------------------------------------------------
DATree::RemoveResult DATree::remove_recursive(DANodeBase* node, uint64_t key,
                                               DAInnerNode* parent, int child_idx) {
    RemoveResult result = {false, false};
    
    if (node->level == 0) {
        // Leaf node
        DALeafNode* leaf = static_cast<DALeafNode*>(node);
        
        // Find the key
        int pos = model_search(leaf->keys, leaf->slotuse, key, leaf->model, leaf->use_model);
        
        if (pos >= leaf->slotuse || leaf->keys[pos] != key) {
            // Key not found
            return result;
        }
        
        result.found = true;
        
        // Remove the key by shifting
        for (int i = pos; i < leaf->slotuse - 1; i++) {
            leaf->keys[i] = leaf->keys[i + 1];
            leaf->values[i] = leaf->values[i + 1];
        }
        leaf->slotuse--;
        
        // Retrain model
        if (leaf->slotuse > 0) {
            retrain_leaf_model(leaf);
        }
        
        // Check for underflow (unless it's the root)
        if (parent && leaf->slotuse < min_leaf_keys()) {
            result.underflow = true;
        }
        
        return result;
    }
    
    // Inner node
    DAInnerNode* inner = static_cast<DAInnerNode*>(node);
    int slot;
    if (inner->use_model && inner->slotuse > 0) {
        int predicted = inner->model.predict(key);
        predicted = std::max(0, std::min((int)inner->slotuse - 1, predicted));
        
        int lo = std::max(0, predicted - (int)inner->model.max_error);
        int hi = std::min((int)inner->slotuse, predicted + (int)inner->model.max_error + 1);
        
        slot = lo;
        while (slot < hi && inner->slotkey[slot] < key) slot++;
        if (slot >= hi && hi < inner->slotuse) {
            while (slot < inner->slotuse && inner->slotkey[slot] < key) slot++;
        }
    } else {
        slot = binary_search_node(inner->slotkey, inner->slotuse, key);
    }
    
    // Recurse
    RemoveResult child_result = remove_recursive(inner->childid[slot], key, inner, slot);
    
    if (!child_result.found) {
        return child_result;
    }
    
    result.found = true;
    
    // Handle child underflow
    if (child_result.underflow) {
        if (inner->childid[slot]->level == 0) {
            handle_leaf_underflow(static_cast<DALeafNode*>(inner->childid[slot]), inner, slot);
        } else {
            handle_inner_underflow(static_cast<DAInnerNode*>(inner->childid[slot]), inner, slot);
        }
    }
    
    // Check if this inner node now underflows
    if (parent && inner->slotuse < min_inner_keys()) {
        result.underflow = true;
    }
    
    return result;
}

// ------------------------------------------------------------------
// Public remove
// ------------------------------------------------------------------
bool DATree::remove(uint64_t key) {
    if (!root_) return false;
    
    RemoveResult result = remove_recursive(root_, key, nullptr, 0);
    
    if (!result.found) return false;
    
    num_items_--;
    
    // Handle root becoming empty
    if (root_->level > 0) {
        DAInnerNode* root_inner = static_cast<DAInnerNode*>(root_);
        if (root_inner->slotuse == 0) {
            // Root has no keys, replace with its only child
            DANodeBase* new_root = root_inner->childid[0];
            root_inner->childid[0] = nullptr; // Prevent deletion of child
            delete root_inner;
            root_ = new_root;
        }
    } else if (root_->slotuse == 0) {
        // Tree is now empty
        delete static_cast<DALeafNode*>(root_);
        root_ = nullptr;
        first_leaf_ = nullptr;
    }
    
    return true;
}
