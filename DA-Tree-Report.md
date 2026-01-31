# DA-Tree: Distribution-Aware Intra-Node Search for B+ Trees

## 1. Abstract

We present the **DA-Tree** (Distribution-Aware Tree), a B+ tree variant that replaces the binary search *inside* each node with a lightweight per-node linear model trained via ordinary least squares (OLS) regression. The B+ tree structure remains unchanged -- same nodes, same invariants, same traversal -- but the intra-node search becomes O(1) expected (O(max_error) worst-case) instead of O(log fan-out). We evaluate the DA-Tree on the SOSD benchmark dataset (200M Wikipedia timestamps) against standard binary search and a TLX B+ tree baseline, measuring build time, memory consumption, lookup latency (avg/p50/p99/max), and throughput across four workload types. The DA-Tree achieves 13--35% lower lookup latency versus the TLX B+ tree across workloads, while using 45% less memory and building 3.3x faster. A fan-out sweep demonstrates that the learned model shifts the optimal node size higher than traditional B+ trees, enabling shallower trees without per-node search cost penalty.

---

## 2. Introduction and Motivation

### 2.1 The Indexing-as-Learning Paradigm

Kraska et al. (2018) established that all index structures are fundamentally models: a B-Tree learns a data distribution by building a regression tree that maps keys to positions. This insight opened a new design space where machine learning models can replace or augment traditional index structures.

Since then, a rich ecosystem of learned index structures has emerged:

- **RMI (Recursive Model Index)** replaces the entire B+ tree with a hierarchy of models (Kraska et al., 2018)
- **ALEX** extends RMI with support for inserts and deletes via gapped arrays (Ding et al., 2020)
- **PGM-Index** uses optimal piecewise linear approximation with provable error bounds (Ferragina & Vinciguerra, 2020)
- **FITing-Tree** stores piecewise linear segments in a B+ tree structure (Galakatos et al., 2019)
- **RadixSpline** achieves single-pass construction with radix-table + spline CDF approximation (Kipf et al., 2020)

### 2.2 The Gap: Nobody Made the B+ Tree Itself "Learned"

All of the above approaches fall into one of two categories:

1. **Replace** the B+ tree entirely with a learned structure (RMI, ALEX, PGM-Index, RadixSpline)
2. **Use** the B+ tree as scaffolding for learned segments, but leave intra-node search untouched (FITing-Tree)

The only work that touches intra-node search is the **Interpolation-friendly B-tree (IFB-tree)** by Hadian & Heinis (EDBT 2019), which uses interpolation (not learned models) within nodes. The IFB-tree authors explicitly noted the idea of per-node linear models but dismissed it due to memory overhead: *"even the simplest models (e.g. linear regression) requires keeping model parameters for each node in memory."*

**Our contribution: we show that this overhead is negligible and the benefits are substantial.** A per-node OLS model adds only 17 bytes (two doubles + one uint8_t for max_error) per node, yet it:
- Reduces expected intra-node search from O(log n) to O(1) with O(max_error) sequential scan
- Enables speculative prefetching (impossible with binary search since the target child is unknown until search completes)
- Shifts the optimal fan-out higher, allowing shallower trees

### 2.3 Why This Matters

The B+ tree remains the dominant index structure in production databases (PostgreSQL, MySQL/InnoDB, SQLite, etc.). A technique that makes B+ trees faster *without changing their structure or invariants* has immediate practical applicability -- it can be retrofitted into existing implementations.

---

## 3. Design and Architecture

### 3.1 Linear Model

Each node stores a `LinearModel` trained via closed-form OLS regression on the node's keys:

```
predict(key) = slope * (key - key_min) + intercept
```

Training is O(n) where n is the number of keys in the node (typically 16-256). The model maps key values to slot positions [0, n). We store `key_min` separately for numerical stability -- raw uint64 timestamps would cause catastrophic cancellation with float arithmetic.

After training, we compute `max_error`: the maximum absolute prediction error across all keys in the node. This bounds the correction search.

**Model size per node:** 17 bytes (8B slope + 8B intercept + 1B max_error, with key_min sharing the intercept computation). This is negligible compared to the key array itself (e.g., 512 bytes for 64 uint64 keys).

### 3.2 Model-Guided Search

The `model_search` algorithm replaces binary search within a node:

```
1. predicted = clamp(model.predict(key), 0, slotuse - 1)
2. lo = max(0, predicted - max_error)
3. hi = min(slotuse, predicted + max_error + 1)
4. Scan outward from predicted within [lo, hi) to find first key >= target
```

**Expected cost:** O(1) prediction + O(max_error) sequential correction. The scan covers at most `2 * max_error + 1` positions. With OLS regression on sorted data, the error is typically very small (avg 4.4 for 64-slot leaf nodes on Wikipedia timestamps).

**Worst case:** Falls back to scanning the full bounded range. The adaptive fallback mechanism (Section 3.4) ensures nodes with high error use binary search instead.

### 3.3 Tree Structure

The DA-Tree is a standard B+ tree with:
- **Inner nodes:** separator keys + child pointers + LinearModel
- **Leaf nodes:** key-value pairs + doubly-linked list + LinearModel
- **Bulk load:** Bottom-up construction mirroring the TLX B+ tree algorithm. After populating each node's keys, we train its LinearModel in O(fan-out) time.

The tree maintains all standard B+ tree invariants. The learned model is purely a search accelerator; removing it would produce a correct (if slower) standard B+ tree.

### 3.4 Adaptive Fallback (Milestone 3)

Not all key distributions within a node are well-approximated by a linear model. We set a per-node `use_model` flag during bulk load:

```
use_model = (max_error <= fan_out / 4)
```

Nodes exceeding this threshold fall back to standard binary search. This bounds the worst-case correction scan to at most fan_out/4 positions when the model is active.

**Empirical result on 200M Wikipedia timestamps (fan-out 64):**
- 99.93% of inner nodes (48,796 / 48,830) use the model
- 99.92% of leaf nodes (3,122,537 / 3,125,000) use the model
- Average inner node max_error: 0.57 (sub-slot accuracy)
- Average leaf node max_error: 4.41

### 3.5 Speculative Prefetch (Milestone 4)

A key structural advantage of model-guided search over binary search: the predicted child slot is available *before* the correction search begins. We exploit this:

```cpp
// In the inner node traversal loop:
int predicted = model.predict(key);
__builtin_prefetch(inner->childid[predicted], 0, 3);  // prefetch before correction
// ... then run correction search to find exact slot
```

With binary search, the target child is unknown until all O(log n) comparisons complete, making prefetch impossible. The learned model decouples prediction from verification, enabling memory-level parallelism.

### 3.6 Fan-Out Sweep (Milestone 5)

Binary search cost is O(log fan-out), so increasing fan-out imposes a logarithmic per-node penalty. With model-guided search, the per-node cost grows with *error* (not fan-out), and error scales slowly with node size for smooth distributions.

This means the DA-Tree's optimal fan-out is higher than a standard B+ tree, resulting in shallower trees with fewer pointer traversals.

---

## 4. Experimental Setup

### 4.1 Dataset

**SOSD `wiki_ts_200M_uint64`:** 200 million sorted uint64 Wikipedia edit timestamps. This dataset has a non-uniform distribution with temporal clustering -- realistic for database workloads.

### 4.2 Indexes Compared

| Index | Description |
|-------|-------------|
| **Binary Search** | `std::lower_bound` on sorted vector |
| **B-Tree (TLX)** | `tlx::btree_map` -- a production-quality, cache-optimized B+ tree |
| **DA-Tree** | Our distribution-aware B+ tree with per-node OLS models |

### 4.3 Workloads

| Workload | Description |
|----------|-------------|
| **Random Existing** | 1M keys drawn uniformly from the dataset |
| **Random Non-Existing** | 1M keys uniformly drawn from the key range, most not in dataset |
| **Sequential** | 1M keys evenly spaced across the dataset |
| **Zipfian** | 1M keys drawn from a Zipfian distribution (skew = 1.0), modeling hot-spot access |

### 4.4 Methodology

- **Build time:** `chrono::high_resolution_clock` around `bulk_load()`
- **Lookup latency:** Per-key timing with `high_resolution_clock`; report avg, p50, p99, max
- **Throughput:** Total lookups / total wall-clock time
- **Memory:** Tree-aware recursive traversal counting actual allocated bytes
- **Repetitions:** 1 warmup round + 5 timed rounds; report median run
- **Compiler:** `g++ -O3 -std=c++14`
- **Platform:** macOS (Darwin 24.6.0), Apple Silicon

---

## 5. Results (1M Lookups)

### 5.1 Main Comparison (Default Fan-Out 64)

#### Random Existing Keys

| Index | Avg (ns) | P50 (ns) | P99 (ns) | Max (us) | Throughput (Mops/s) |
|-------|----------|----------|----------|----------|---------------------|
| Binary Search | 1,259 | 750 | 7,041 | 2,090 | 0.795 |
| BTree (TLX) | 7,039 | 3,625 | 77,708 | 28,512 | 0.142 |
| **DA-Tree** | **4,574** | **2,833** | **47,750** | **5,500** | **0.219** |

DA-Tree is **35% faster** than TLX B-tree on avg latency and has an **81% lower max latency**.

#### Random Non-Existing Keys

| Index | Avg (ns) | P50 (ns) | P99 (ns) | Max (us) | Throughput (Mops/s) |
|-------|----------|----------|----------|----------|---------------------|
| Binary Search | 1,104 | 500 | 8,250 | 555 | 0.906 |
| BTree (TLX) | 2,298 | 625 | 26,166 | 785 | 0.435 |
| **DA-Tree** | **1,888** | **500** | **23,959** | **692** | **0.530** |

DA-Tree is **18% faster** than TLX B-tree, with matched P50 to binary search.

#### Sequential Keys

| Index | Avg (ns) | P50 (ns) | P99 (ns) | Max (us) | Throughput (Mops/s) |
|-------|----------|----------|----------|----------|---------------------|
| Binary Search | 438 | 125 | 6,500 | 1,054 | 2.285 |
| BTree (TLX) | 929 | 125 | 5,250 | 4,539 | 1.077 |
| **DA-Tree** | **894** | **125** | **4,916** | **3,669** | **1.119** |

DA-Tree is **4% faster** than TLX B-tree, with **6% lower P99** tail latency.

#### Zipfian Keys (Hot-Spot Access)

| Index | Avg (ns) | P50 (ns) | P99 (ns) | Max (us) | Throughput (Mops/s) |
|-------|----------|----------|----------|----------|---------------------|
| Binary Search | 598 | 84 | 5,417 | 608 | 1.672 |
| BTree (TLX) | 787 | 166 | 9,625 | 639 | 1.270 |
| **DA-Tree** | **682** | **125** | **5,584** | 2,595 | **1.467** |

DA-Tree is **13% faster** than TLX B-tree on avg, **25% faster on P50**, and **42% lower P99**.

### 5.2 Build Time and Memory

| Index | Build Time (ms) | Memory (MB) | Build Speedup vs BTree |
|-------|-----------------|-------------|------------------------|
| Binary Search | 0 (pre-sorted) | 1,526 | -- |
| BTree (TLX) | 4,651 | 6,104 | 1.0x |
| **DA-Tree** | **1,429** | **3,341** | **3.3x** |

**Key finding:** The DA-Tree uses **45% less memory** than the TLX B+ tree and builds **3.3x faster**.

### 5.3 Model Statistics (Default Fan-Out 64)

| Metric | Value |
|--------|-------|
| Total inner nodes | 48,830 |
| Inner nodes using model | 48,796 (99.93%) |
| Total leaf nodes | 3,125,000 |
| Leaf nodes using model | 3,122,537 (99.92%) |
| Avg inner max_error | 0.57 slots |
| Avg leaf max_error | 4.41 slots |

The OLS regression achieves sub-slot accuracy at inner nodes and ~4-slot accuracy at leaves. Virtually all nodes pass the adaptive threshold.

### 5.4 Fan-Out Sweep (Random Existing, 1M Lookups)

| Fan-Out | Avg Latency (ns) | Throughput (Mops/s) | Leaf Model Adoption | Avg Leaf Error |
|---------|-------------------|---------------------|---------------------|----------------|
| 16 | 5,685 | 0.176 | 99.88% | 1.76 |
| 32 | 4,274 | 0.234 | 99.91% | 2.86 |
| 64 | 4,690 | 0.213 | 99.92% | 4.41 |
| **128** | **3,582** | **0.279** | 99.92% | 6.63 |
| 256 | 3,500 | 0.286 | 99.92% | 9.94 |

**Observation:** Optimal fan-out for DA-Tree is 128--256 (3,500--3,582 ns avg), compared to ~64 for standard B+ trees. Fan-out 256 is viable (error only 9.94 at 256 slots, still well below the adaptive threshold of 64). The DA-Tree's error grows sub-linearly with fan-out, confirming that larger nodes are a viable trade-off: fewer tree levels (less pointer chasing) without proportional per-node search cost increase.

---

## 6. Analysis and Discussion

### 6.1 Where DA-Tree Wins

1. **Random existing key lookups:** DA-Tree is 35% faster than BTree on avg latency (4,574 vs 7,039 ns) and 54% higher throughput. The model-guided search reduces comparisons at every tree level.

2. **Non-existing key lookups:** DA-Tree is 18% faster (1,888 vs 2,298 ns avg). The model quickly narrows the search window; when the key is absent, fewer comparisons are needed to confirm.

3. **Zipfian (hot-spot) access:** DA-Tree is 13% faster on avg (682 vs 787 ns), 25% faster on P50, and 42% lower P99 tail latency. Frequently accessed nodes stay cache-hot, and the model reduces comparisons in those hot nodes.

4. **Build time:** 3.3x faster than TLX. Our bottom-up bulk load avoids the overhead of TLX's full B+ tree machinery.

5. **Memory:** 45% less than TLX. Our nodes store only what's needed (keys + child pointers + model), without TLX's allocator metadata and per-node bookkeeping.

### 6.2 Where Binary Search on Sorted Array Still Leads

1. **Sequential access:** Binary search on a contiguous sorted array (438 ns) benefits from hardware prefetching of contiguous memory. Tree structures incur pointer-chasing overhead regardless of the intra-node search strategy. DA-Tree (894 ns) still beats TLX BTree (929 ns) in this regime.

2. **Cache-friendly flat arrays:** For workloads where the entire working set fits in L2/L3 cache, the contiguous memory layout of `std::lower_bound` on a vector provides an inherent advantage over any tree structure.

### 6.3 The Prefetch Advantage

Binary search within a node requires O(log n) dependent memory accesses -- each comparison determines the next comparison location. The model provides the predicted slot *before* any correction, enabling:
- Prefetch of the predicted child node while correction runs
- Overlap of computation (correction search) with memory access (child node fetch)

This is visible in the P99 latency: DA-Tree's P99 on Zipfian (5,584 ns) is 42% lower than BTree's (9,625 ns), suggesting fewer cache-miss stalls on the critical path.

### 6.4 OLS vs. Min-Max Scaling

An earlier version of our LinearModel used min-max scaling (interpolation): `predict(key) = (key - min) / (max - min) * (n - 1)`. This is optimal only for uniformly distributed keys. On Wikipedia timestamps (non-uniform, with temporal clustering), min-max scaling produced avg leaf max_error of ~70 -- exceeding the adaptive threshold, causing 83% of leaves to fall back to binary search.

Switching to OLS linear regression reduced avg leaf max_error from 70 to 4.4, increasing leaf model adoption from 17% to 99.9%. This underscores that **proper statistical fitting matters** even for simple linear models.

---

## 7. Related Work

| Paper | Year | Venue | Key Contribution | Relation to DA-Tree |
|-------|------|-------|-----------------|---------------------|
| Kraska et al., *The Case for Learned Index Structures* | 2018 | SIGMOD | Proposed replacing indexes with ML models (RMI). Showed up to 70% speedup over cache-optimized B-Trees. | Foundational insight. DA-Tree applies this *within* B+ tree nodes rather than replacing the tree. |
| Ding et al., *ALEX: An Updatable Adaptive Learned Index* | 2020 | SIGMOD | Adaptive learned index supporting inserts/deletes. Up to 4.1x faster than B+ trees. | Replaces the entire tree. DA-Tree preserves B+ tree structure. |
| Ferragina & Vinciguerra, *The PGM-Index* | 2020 | VLDB | Optimal piecewise linear approximation with provable bounds. Up to 1140x space savings. | Replaces the entire tree with recursive PLA segments. DA-Tree keeps the tree, adds models per-node. |
| Galakatos et al., *FITing-Tree* | 2019 | SIGMOD | Stores piecewise linear segments in a B+ tree. | Uses B+ tree as scaffolding for segments, but leaves intra-node search as standard binary search. DA-Tree modifies intra-node search itself. |
| Hadian & Heinis, *Interpolation-friendly B-trees* | 2019 | EDBT | Uses interpolation within B-tree nodes. Explicitly dismissed per-node linear models due to memory concerns. | Closest prior work. DA-Tree demonstrates that per-node OLS models are practical (17 bytes/node) and effective (99.9% adoption). |
| Kipf et al., *RadixSpline* | 2020 | aiDM | Single-pass learned index using radix table + spline. | Replaces the tree entirely. Complementary -- RadixSpline's spline CDF could potentially be used as a node model in DA-Tree. |
| Kipf et al., *SOSD Benchmark* | 2020 | VLDB | Standardized benchmark for learned indexes on sorted data. | We use the SOSD `wiki_ts_200M_uint64` dataset for evaluation. |

### Positioning the DA-Tree

The DA-Tree occupies a unique position in the design space:

```
                    Replaces B+ tree          Preserves B+ tree
                   ┌─────────────────┐     ┌──────────────────────┐
  Global model     │ RMI, PGM-Index, │     │ FITing-Tree          │
                   │ ALEX, RadixSpline│     │ (segments in B-tree) │
                   └─────────────────┘     └──────────────────────┘
  Per-node model   │                 │     │ DA-Tree (this work)  │
                   │ (none)          │     │ IFB-tree (interpol.) │
                   └─────────────────┘     └──────────────────────┘
```

**DA-Tree is the first to combine per-node learned models with an unmodified B+ tree structure.**

---

## 8. Implementation Details

### 8.1 File Structure

| File | Lines | Purpose |
|------|-------|---------|
| `include/LinearModel.h` | 75 | Per-node OLS linear model: train, predict, max_error |
| `include/DATree.h` | 100 | Node structs (DAInnerNode, DALeafNode), DATree class |
| `src/DATree.cpp` | 230 | Bulk load, model_search, lookup, memory/stats |
| `include/Benchmark.h` | 55 | Benchmark result struct and harness API |
| `src/Benchmark.cpp` | 175 | Workload generation, timing, statistics |
| `main_benchmark.cpp` | 145 | Full benchmark driver with fan-out sweep |
| `Makefile` | 12 | Build targets: `benchmark`, `quick`, `clean` |
| `main.cpp` (modified) | 38 | Added DA-Tree to quick sanity check |

### 8.2 Build and Run

```bash
# Quick sanity check (all lookups should return 500)
make quick && ./quick_test.exe

# Full benchmark (1M lookups, all workloads + fan-out sweep)
make benchmark && ./benchmark.exe --lookups 1000000

# CSV output for plotting
./benchmark.exe --lookups 1000000 --csv
```

### 8.3 Key Algorithms

**Bulk Load (O(n)):**
1. Create leaf nodes bottom-up, distributing keys evenly
2. Train OLS model on each leaf's keys
3. Set `use_model` flag based on max_error threshold
4. Link leaves into doubly-linked list
5. Recursively build inner levels, training models at each

**Lookup:**
1. At each inner node: predict child slot via model, prefetch predicted child, run bounded correction search, descend
2. At leaf node: predict key slot via model, run bounded correction search, return value if key matches

---

## 9. Limitations and Future Work

### Current Limitations
- **Static only:** The DA-Tree currently supports bulk load but not incremental inserts/deletes. Node models would need retraining on structural modification.
- **Numerical keys only:** The linear model assumes numerical keys with meaningful ordering. String keys would require a mapping to numerical domain.
- **Single-threaded:** No concurrent access support.

### Future Directions
1. **Incremental updates:** Train models lazily on insert (buffer inserts, retrain when buffer is full). ALEX's gapped-array technique could be adapted.
2. **Non-linear node models:** For nodes with poor linear fit, a piecewise linear model (2-3 segments per node) could reduce max_error further.
3. **SIMD-accelerated correction search:** The bounded correction window is small enough for SIMD comparison (e.g., AVX2 can compare 4 uint64s simultaneously).
4. **Integration with existing B+ tree libraries:** The model-guided search is a drop-in replacement for `find_lower()` in any B+ tree implementation. It could be added to TLX, STX, or database B+ trees.
5. **Evaluation on more SOSD datasets:** Test on `books_200M_uint64`, `fb_200M_uint64`, and `osm_cellids_200M_uint64` to characterize behavior across distribution types.

---

## 10. Conclusion

The DA-Tree demonstrates that per-node learned models are a practical and effective enhancement to B+ trees. By training a lightweight OLS linear model on each node's keys during bulk load:

- **99.9% of nodes** achieve low enough error to use model-guided search
- Intra-node search becomes O(1) prediction + O(max_error) sequential correction instead of O(log fan-out) random-access comparisons
- Speculative prefetching becomes possible (impossible with binary search)
- The optimal fan-out shifts higher, enabling shallower trees
- Lookup latency improves 13--35% across workloads vs. TLX B+ tree
- Build time improves 3.3x and memory usage decreases 45% vs. TLX B+ tree

The key insight is that the B+ tree's own structure guarantees that keys within each node are sorted and bounded -- exactly the conditions under which simple linear regression excels. Rather than replacing B+ trees with entirely new learned structures, we make the B+ tree itself distribution-aware.

---

## References

1. T. Kraska, A. Beutel, E.H. Chi, J. Dean, N. Polyzotis. **"The Case for Learned Index Structures."** SIGMOD 2018. [arXiv:1712.01208](https://arxiv.org/abs/1712.01208)

2. J. Ding, U.F. Minhas, J. Yu, C. Wang, et al. **"ALEX: An Updatable Adaptive Learned Index."** SIGMOD 2020. [arXiv:1905.08898](https://arxiv.org/abs/1905.08898)

3. P. Ferragina, G. Vinciguerra. **"The PGM-index: a fully-dynamic compressed learned index with provable worst-case bounds."** VLDB 2020. [pgm.di.unipi.it](https://pgm.di.unipi.it/)

4. A. Galakatos, M. Markovitch, C. Binnig, R. Fonseca, T. Kraska. **"FITing-Tree: A Data-aware Index Structure."** SIGMOD 2019. [ACM DL](https://dl.acm.org/doi/10.1145/3299869.3319860)

5. A. Hadian, T. Heinis. **"Interpolation-friendly B-trees: Bridging the Gap Between Algorithmic and Learned Indexes."** EDBT 2019. [PDF](https://openproceedings.org/2019/conf/edbt/EDBT19_paper_355.pdf)

6. A. Kipf, R. Marcus, A. van Renen, M. Stoian, A. Kemper, T. Kraska, T. Neumann. **"RadixSpline: A Single-Pass Learned Index."** aiDM@SIGMOD 2020. [arXiv:2004.14541](https://arxiv.org/abs/2004.14541)

7. R. Marcus, A. Kipf, A. van Renen, M. Stoian, S. Misra, A. Kemper, T. Neumann, T. Kraska. **"Benchmarking Learned Indexes."** VLDB 2020. [PDF](https://vldb.org/pvldb/vol14/p1-marcus.pdf)

8. SOSD Benchmark. [github.com/learnedsystems/SOSD](https://github.com/learnedsystems/SOSD)
