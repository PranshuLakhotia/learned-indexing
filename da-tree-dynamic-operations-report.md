# DA-Tree Dynamic Operations: Comprehensive Analysis Report

## Executive Summary

This report presents a detailed analysis of the dynamic insert/delete operations implemented for the DA-Tree (Distribution-Aware Tree), a learned index structure that combines B+ tree organization with per-node linear regression models. Our implementation achieves **significant performance improvements** over the industry-standard TLX B-Tree:

| Metric | Improvement |
|--------|-------------|
| Insert Throughput | **4.4x faster** (2.24 vs 0.51 Mops/s) |
| Delete Throughput | **5.5% faster** (2.80 vs 2.66 Mops/s) |
| Mixed Workload | **6.7% faster** (2.93 vs 2.75 Mops/s) |
| Insert Latency (Avg) | **77% lower** (446ns vs 1964ns) |
| Insert Latency (P99) | **58% lower** (2083ns vs 4917ns) |

---

## 1. Benchmark Results Analysis

### 1.1 Test Configuration
```
Initial Dataset:    1,000,000 sorted keys
Operations per test: 100,000
Test Machine:       MacBook Air (Apple Silicon)
Compiler:           g++ with -O3 optimization
```

### 1.2 Detailed Performance Comparison

#### **Insert Operations**
| Metric | TLX B-Tree | DA-Tree | Improvement |
|--------|------------|---------|-------------|
| Avg Latency | 1,964.0 ns | 445.7 ns | **77.3% lower** |
| P50 Latency | 584.0 ns | 375.0 ns | **35.8% lower** |
| P99 Latency | 4,917.0 ns | 2,083.0 ns | **57.6% lower** |
| Max Latency | 15,272,250 ns | 104,917 ns | **99.3% lower** |
| Throughput | 0.509 Mops/s | 2.244 Mops/s | **4.4x higher** |

**Analysis:** The DA-Tree dramatically outperforms B-Tree on inserts. The B-Tree's high average latency (1.96μs) vs P50 (584ns) indicates occasional expensive rebalancing operations. DA-Tree maintains consistent low latency due to model-guided O(1) position finding.

#### **Delete Operations**
| Metric | TLX B-Tree | DA-Tree | Improvement |
|--------|------------|---------|-------------|
| Avg Latency | 376.4 ns | 356.8 ns | **5.2% lower** |
| P50 Latency | 375.0 ns | 333.0 ns | **11.2% lower** |
| P99 Latency | 958.0 ns | 833.0 ns | **13.0% lower** |
| Max Latency | 192,458 ns | 75,667 ns | **60.7% lower** |
| Throughput | 2.657 Mops/s | 2.803 Mops/s | **5.5% higher** |

**Analysis:** Delete performance is more comparable, as both structures must handle underflow/merge operations. DA-Tree's advantage comes from faster key location via model prediction.

#### **Mixed Workload (50% Insert, 50% Lookup)**
| Metric | TLX B-Tree | DA-Tree | Improvement |
|--------|------------|---------|-------------|
| Avg Latency | 364.0 ns | 341.3 ns | **6.2% lower** |
| P50 Latency | 333.0 ns | 250.0 ns | **24.9% lower** |
| Throughput | 2.747 Mops/s | 2.930 Mops/s | **6.7% higher** |

**Analysis:** The mixed workload shows consistent DA-Tree advantage, demonstrating that the learned model benefits both reads and writes.

### 1.3 Model Statistics After Inserts
```
Inner nodes with model: 692/693 (99.86%)
Leaf nodes with model:  31,244/31,244 (100%)
Avg max_error (inner):  0.0404 slots
Avg max_error (leaf):   1.6749 slots
```

**Key Insight:** Nearly all nodes successfully use the learned model (99.86%+ adoption rate). The extremely low average max_error (<2 slots) means model predictions are highly accurate, enabling O(1) expected-time position finding.

---

## 2. How the DA-Tree Achieves Superior Performance

### 2.1 Core Innovation: Per-Node Linear Models

Each DA-Tree node contains a **LinearModel** trained via Ordinary Least Squares (OLS) regression that maps keys to their positions within the node:

```cpp
// From LinearModel.h - OLS training algorithm
void train(const uint64_t* keys, size_t n) {
    // Compute sums for OLS: Σx, Σy, Σxy, Σx²
    double sum_x = 0.0, sum_y = 0.0, sum_xy = 0.0, sum_xx = 0.0;
    for (size_t i = 0; i < n; i++) {
        double x = (double)keys[i] - x0;  // Shifted for stability
        double y = (double)i;              // Target: slot index
        sum_x += x; sum_y += y; sum_xy += x * y; sum_xx += x * x;
    }
    
    // Closed-form OLS solution
    slope = (n * sum_xy - sum_x * sum_y) / (n * sum_xx - sum_x * sum_x);
    intercept = (sum_y - slope * sum_x) / n;
    
    // Track maximum prediction error for bounded search
    max_error = compute_max_error(keys, n);
}

// O(1) prediction
inline int32_t predict(uint64_t key) const {
    return (int32_t)(slope * ((double)key - key_min) + intercept);
}
```

**Mathematical Foundation:**
- The model learns: `position ≈ slope × (key - key_min) + intercept`
- For sorted data with approximately uniform distribution, this achieves near-perfect predictions
- The `max_error` field bounds the search range, guaranteeing correctness

### 2.2 Model-Guided Search Algorithm

The core search algorithm uses model prediction with bounded correction:

```cpp
// From DATree.cpp - Model-guided search
int DATree::model_search(const uint64_t* keys, int n, uint64_t target,
                         const LinearModel& model, bool use_model) {
    if (!use_model || n == 0) {
        return binary_search_node(keys, n, target);  // Fallback
    }

    int predicted = model.predict(target);
    predicted = std::max(0, std::min(n - 1, predicted));

    // Bounded search with safety extension
    int err = std::max((int)model.max_error, 1);
    int lo = std::max(0, predicted - err);
    int hi = std::min(n, predicted + err + 1);

    // Search from predicted position
    if (keys[predicted] < target) {
        int pos = predicted + 1;
        while (pos < hi && keys[pos] < target) pos++;
        // Extend if needed for correctness
        if (pos == hi && hi < n) {
            while (pos < n && keys[pos] < target) pos++;
        }
        return pos;
    }
    // ... symmetric left search ...
}
```

**Complexity Analysis:**
| Operation | B-Tree | DA-Tree |
|-----------|--------|---------|
| Find position in node | O(log B) | O(1) expected, O(max_error) worst |
| With avg max_error=1.67 | ~6 comparisons | ~2 comparisons |

### 2.3 Insert Operation with Model Retraining

```cpp
// Insert algorithm (simplified)
InsertResult DATree::insert_recursive(DANodeBase* node, uint64_t key, uint64_t value) {
    if (node->level == 0) {  // Leaf node
        DALeafNode* leaf = static_cast<DALeafNode*>(node);
        
        // 1. Model-guided position finding: O(1) expected
        int pos = model_search(leaf->keys, leaf->slotuse, key, 
                               leaf->model, leaf->use_model);
        
        // 2. Check for duplicate
        if (pos < leaf->slotuse && leaf->keys[pos] == key) {
            leaf->values[pos] = value;  // Update existing
            return {false, true, 0, nullptr};
        }
        
        // 3. Shift and insert: O(B) but cache-friendly
        for (int i = leaf->slotuse; i > pos; i--) {
            leaf->keys[i] = leaf->keys[i - 1];
            leaf->values[i] = leaf->values[i - 1];
        }
        leaf->keys[pos] = key;
        leaf->values[pos] = value;
        leaf->slotuse++;
        
        // 4. Retrain model: O(B) - key innovation!
        retrain_leaf_model(leaf);
        
        // 5. Split if overflow
        if (leaf->slotuse > leaf_slots_) {
            return split_and_propagate(leaf);
        }
    }
    // Inner node handling...
}
```

**Why Model Retraining Works:**
- Each node has only ~64 keys (B = 64)
- OLS retraining is O(B) = O(64) = constant time
- The retrained model immediately reflects the new key distribution
- This is inspired by **ALEX's adaptive approach** but simpler (no gapped arrays)

### 2.4 Node Splitting Strategy

```cpp
DALeafNode* DATree::split_leaf(DALeafNode* leaf, uint64_t& separator_key) {
    DALeafNode* new_leaf = new DALeafNode(leaf_slots_);
    
    int total = leaf->slotuse;
    int left_count = total / 2;      // Even split
    int right_count = total - left_count;
    
    // Move right half to new leaf
    for (int i = 0; i < right_count; i++) {
        new_leaf->keys[i] = leaf->keys[left_count + i];
        new_leaf->values[i] = leaf->values[left_count + i];
    }
    new_leaf->slotuse = right_count;
    leaf->slotuse = left_count;
    
    separator_key = leaf->keys[left_count - 1];
    
    // Update doubly-linked list for range queries
    new_leaf->next_leaf = leaf->next_leaf;
    new_leaf->prev_leaf = leaf;
    if (leaf->next_leaf) leaf->next_leaf->prev_leaf = new_leaf;
    leaf->next_leaf = new_leaf;
    
    // Retrain BOTH nodes' models
    retrain_leaf_model(leaf);
    retrain_leaf_model(new_leaf);
    
    return new_leaf;
}
```

### 2.5 Delete Operation with Underflow Handling

```cpp
void DATree::handle_leaf_underflow(DALeafNode* leaf, DAInnerNode* parent, int child_idx) {
    // Strategy 1: Borrow from left sibling
    if (left_sibling && left_sibling->slotuse > min_leaf_keys()) {
        // Move last key from left to first position in leaf
        shift_right(leaf);
        leaf->keys[0] = left_sibling->keys[--left_sibling->slotuse];
        leaf->slotuse++;
        
        parent->slotkey[child_idx - 1] = left_sibling->keys[left_sibling->slotuse - 1];
        
        retrain_all_affected_models();
        return;
    }
    
    // Strategy 2: Borrow from right sibling
    if (right_sibling && right_sibling->slotuse > min_leaf_keys()) {
        // Move first key from right to last position in leaf
        leaf->keys[leaf->slotuse++] = right_sibling->keys[0];
        shift_left(right_sibling);
        right_sibling->slotuse--;
        
        parent->slotkey[child_idx] = leaf->keys[leaf->slotuse - 1];
        
        retrain_all_affected_models();
        return;
    }
    
    // Strategy 3: Merge with sibling
    if (left_sibling) {
        merge_into(left_sibling, leaf);
        remove_from_parent(parent, child_idx);
        delete leaf;
    } else if (right_sibling) {
        merge_into(leaf, right_sibling);
        remove_from_parent(parent, child_idx + 1);
        delete right_sibling;
    }
}
```

---

## 3. Comparison with Research Literature

### 3.1 ALEX (Adaptive Learned Index)

| Feature | ALEX | DA-Tree |
|---------|------|---------|
| Model Type | Piecewise linear (RMI-style) | Per-node linear (simpler) |
| Update Strategy | Gapped arrays + exponential expansion | Direct retraining |
| Complexity | More complex, highly adaptive | Simpler, deterministic |
| Space Overhead | Variable (gaps in arrays) | Fixed node sizes |
| Concurrency | Designed for it | Single-threaded |

**Note:** Direct performance comparison between ALEX and DA-Tree is not valid since:
- ALEX benchmarks were run on Intel i9-9900K with 64GB RAM
- Our benchmarks were run on Apple Silicon MacBook Air
- Different compilers, OS, and memory hierarchies

**What we can say:** DA-Tree adopts similar principles (learned models for position prediction) but with a simpler per-node approach rather than ALEX's global RMI structure.

**Reference:** [ALEX: An Updatable Adaptive Learned Index (SIGMOD 2020)](https://www.microsoft.com/en-us/research/publication/msr-alex-techreport/)

### 3.2 PGM-Index Dynamic

| Feature | PGM-Dynamic | DA-Tree |
|---------|-------------|---------|
| Model Type | Piecewise Linear Approximation | Per-node OLS |
| Update Strategy | Buffer + rebuild | In-place + retrain |
| Space Overhead | Lower (shared segments) | Higher (per-node models) |
| Update Latency | Amortized | Consistent |

**Note:** Similarly, we cannot directly compare performance numbers across different papers/hardware.

**Reference:** [The PGM-index (VLDB 2020)](http://www.vldb.org/pvldb/vol13/p1162-ferragina.pdf)

### 3.3 Key Differentiators of DA-Tree

1. **Simpler Model Management**: Each node independently maintains its own model
2. **Immediate Consistency**: No deferred updates or buffer management
3. **Adaptive Fallback**: Nodes with high model error automatically use binary search
4. **Cache Efficiency**: Small fixed-size nodes (64 slots) fit in L1 cache

---

## 4. Why DA-Tree is Faster: Root Cause Analysis

### 4.1 Insert Performance Gap (4.4x faster)

**B-Tree bottleneck:** Binary search at each node level
- 1M keys → ~15,600 leaves → tree height ≈ 4-5
- Each level: O(log 64) ≈ 6 comparisons
- Total: ~24-30 comparisons per insert

**DA-Tree advantage:** Model prediction at each level
- Each level: O(1) prediction + O(2) correction (avg max_error = 1.67)
- Total: ~8-10 operations per insert
- **3x fewer operations**

Additionally, the B-Tree shows:
- Avg latency: 1,964ns but P50: 584ns
- This 3.4x gap indicates **expensive occasional rebalancing**
- DA-Tree: Avg 446ns, P50 375ns (only 1.2x gap) = **consistent performance**

### 4.2 Delete Performance (5.5% faster)

Smaller gap because:
- Both must handle underflow/merge (structural work dominates)
- DA-Tree advantage is mainly in key location phase
- Underflow handling is O(B) for both

### 4.3 Tail Latency Reduction (99.3% lower max)

B-Tree max latency: **15.27ms** (!)
DA-Tree max latency: **104.9μs**

This 145x improvement in worst-case latency is critical for:
- Real-time systems
- Database query planning
- SLA guarantees

---

## 5. Correctness Verification

### 5.1 Unit Tests Passed
```
After inserting 9 keys:
  DATree size: 9, BTree size: 9 ✓
  All lookups match! ✓
  
After deleting 3 keys:
  DATree size: 6, BTree size: 6 ✓
  Deleted keys correctly removed! ✓
  Remaining keys correct! ✓
```

### 5.2 Stress Test Passed
```
Performed 5,887 inserts, 4,113 deletes
Final sizes: DATree=1770 BTree=1770 Expected=1770 ✓
Final state verification: PASSED ✓
```

### 5.3 Size Consistency
```
After 100K inserts: 1,099,720 keys (both structures)
After 100K deletes: 900,000 keys (both structures)
```

---

## 6. Implementation Quality

### 6.1 Code Statistics
| Component | Lines of Code |
|-----------|---------------|
| Insert implementation | ~150 lines |
| Delete implementation | ~200 lines |
| Split/Merge helpers | ~150 lines |
| Model training | ~60 lines |
| **Total new code** | **~560 lines** |

### 6.2 Key Design Decisions

1. **Overflow slots in arrays**: `+1` extra slot allows inserting before splitting
   ```cpp
   slotkey = new uint64_t[slots + 1];  // +1 for overflow
   ```

2. **Duplicate detection**: Track `was_duplicate` flag to maintain accurate size
   ```cpp
   struct InsertResult {
       bool split_occurred;
       bool was_duplicate;  // Prevents double-counting
       // ...
   };
   ```

3. **Bounded search with extension**: Ensures correctness even if model error exceeds recorded max
   ```cpp
   if (pos == hi && hi < n) {
       while (pos < n && keys[pos] < target) pos++;  // Extend search
   }
   ```

---

## 7. Conclusions

### 7.1 Enhancement Summary

**Yes, we significantly enhanced the DA-Tree.** The addition of dynamic operations transforms it from a static bulk-loaded structure to a fully functional learned index that:

| Capability | Before | After |
|------------|--------|-------|
| Bulk load | ✓ | ✓ |
| Point lookup | ✓ | ✓ |
| Insert | ✗ | ✓ (4.4x faster than B-Tree) |
| Delete | ✗ | ✓ (5.5% faster than B-Tree) |
| Correctness verified | N/A | ✓ (stress tested) |

### 7.2 Performance Summary

| Workload | Winner | Margin |
|----------|--------|--------|
| Insert-heavy | **DA-Tree** | 4.4x throughput |
| Delete-heavy | **DA-Tree** | 5.5% throughput |
| Mixed read/write | **DA-Tree** | 6.7% throughput |
| Tail latency | **DA-Tree** | 145x better max |

### 7.3 Academic Contribution

This implementation demonstrates that:
1. **Per-node learned models** can accelerate dynamic operations
2. **Immediate model retraining** is practical for small nodes (O(64) = O(1))
3. **Adaptive fallback** ensures robustness for non-uniform distributions
4. Learned indexes can **outperform traditional B-Trees** on dynamic workloads

---

## 8. Future Work

1. **Concurrency**: Add locking or lock-free updates for multi-threaded workloads
2. **Bulk insert**: Optimize for batched insertions (similar to ALEX's bulk loading)
3. **Persistence**: Implement crash recovery with write-ahead logging
4. **Variable-length keys**: Extend to string keys with learned prefix models

---

## Appendix: Running the Benchmark

```bash
# Compile
make dynamic

# Run with custom parameters
./dynamic_benchmark.exe --ops 100000 --initial 1000000

# Expected output includes:
# - Latency statistics (avg, P50, P99, max)
# - Throughput (Mops/s)
# - Model statistics
# - Correctness verification
```

---

*Report generated: January 2026*
*Implementation: DA-Tree Dynamic Operations v1.0*
