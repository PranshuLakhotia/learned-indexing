# Benchmark Results - Learned Indexing Project

**Dataset**: Wikipedia Timestamps (200M uint64 keys, ~1.6GB)  
**Test Machine**: macOS  
**Date**: February 2, 2026  
**Lookups per workload**: 1,000,000

---

## Table 1: Index Build Statistics

| Index | Build Time (ms) | Memory (MB) | Additional Info |
|-------|-----------------|-------------|-----------------|
| **Binary Search** | 0 | 1,525.88 | No index structure needed |
| **B-Tree (TLX)** | 3,917.28 | 6,103.52 | Standard B-tree |
| **DA-Tree** | 2,461.83 | 3,438.07 | Distribution-Aware Tree |
| **PGM-Index** | 2,092.25 | 1,526.45 | 37,516 segments, 4 levels, index: 590 KB |

**Key Observations**:
- PGM-Index has the fastest build time and lowest memory usage
- DA-Tree is 37% faster to build than B-Tree
- DA-Tree uses 44% less memory than B-Tree
- PGM-Index overhead is only 590 KB for 200M keys

---

## Table 2: Lookup Performance - Random Existing Keys

| Index | Avg (ns) | P50 (ns) | P99 (ns) | Max (ns) | Throughput (Mops/s) |
|-------|----------|----------|----------|----------|---------------------|
| **Binary Search** | 1,111 | 667 | 5,666 | 1,532,040 | 0.90 |
| **B-Tree** | 3,957 | 2,750 | 34,625 | 7,376,880 | 0.25 |
| **DA-Tree** | 3,355 | 2,334 | 30,042 | 1,102,960 | 0.30 |
| **PGM-Index** | 866 | 209 | 5,334 | 784,542 | **1.16** |

**Winner**: PGM-Index (1.16 Mops/s, 28% faster than Binary Search)

---

## Table 3: Lookup Performance - Random Non-Existing Keys

| Index | Avg (ns) | P50 (ns) | P99 (ns) | Max (ns) | Throughput (Mops/s) |
|-------|----------|----------|----------|----------|---------------------|
| **Binary Search** | 1,914 | 667 | 16,334 | 927,875 | 0.52 |
| **B-Tree** | 2,160 | 625 | 23,250 | 1,219,790 | 0.46 |
| **DA-Tree** | 2,060 | 500 | 23,709 | 1,479,210 | 0.49 |
| **PGM-Index** | 641 | 208 | 4,375 | 622,667 | **1.56** |

**Winner**: PGM-Index (1.56 Mops/s, 3x faster than others)

---

## Table 4: Lookup Performance - Sequential Access

| Index | Avg (ns) | P50 (ns) | P99 (ns) | Max (ns) | Throughput (Mops/s) |
|-------|----------|----------|----------|----------|---------------------|
| **Binary Search** | 588 | 125 | 7,959 | 1,047,210 | 1.70 |
| **B-Tree** | 936 | 125 | 5,458 | 3,653,880 | 1.07 |
| **DA-Tree** | 842 | 125 | 4,792 | 3,878,830 | 1.19 |
| **PGM-Index** | 372 | 83 | 3,000 | 1,331,540 | **2.68** |

**Winner**: PGM-Index (2.68 Mops/s, 58% faster than Binary Search)

---

## Table 5: Lookup Performance - Zipfian (Skewed) Access

| Index | Avg (ns) | P50 (ns) | P99 (ns) | Max (ns) | Throughput (Mops/s) |
|-------|----------|----------|----------|----------|---------------------|
| **Binary Search** | 515 | 84 | 4,500 | 2,453,000 | 1.94 |
| **B-Tree** | 742 | 167 | 6,500 | 693,708 | 1.35 |
| **DA-Tree** | 665 | 166 | 5,208 | 1,643,670 | 1.50 |
| **PGM-Index** | 210 | 42 | 2,041 | 226,125 | **4.76** |

**Winner**: PGM-Index (4.76 Mops/s, 2.5x faster than Binary Search)

---

## Table 6: DA-Tree Model Statistics (Fan-out = 64)

| Metric | Value |
|--------|-------|
| Inner nodes total | 48,830 |
| Inner nodes with model | 48,796 (99.9%) |
| Leaf nodes total | 3,125,000 |
| Leaf nodes with model | 3,122,537 (99.9%) |
| Avg inner max_error | 0.57 |
| Avg leaf max_error | 4.41 |

---

## Table 7: DA-Tree Fan-out Sweep (Random Existing Lookups)

| Fan-out | Build (ms) | Memory (MB) | Avg (ns) | P50 (ns) | P99 (ns) | Throughput (Mops/s) |
|---------|------------|-------------|----------|----------|----------|---------------------|
| 16 | 3,405 | 4,655 | 5,230 | 3,375 | 44,416 | 0.19 |
| 32 | 3,433 | 3,834 | 4,538 | 2,875 | 50,541 | 0.22 |
| **64** | **2,306** | **3,438** | **3,743** | **2,625** | **43,166** | **0.27** |
| 128 | 2,213 | 3,244 | 4,466 | 2,667 | 52,042 | 0.22 |
| 256 | 1,870 | 3,147 | 4,131 | 2,500 | 52,334 | 0.24 |

**Optimal Fan-out**: 64 (best throughput/latency balance)

---

## Table 8: Fan-out Model Statistics

| Fan-out | Inner Nodes | Inner w/ Model | Leaf Nodes | Leaf w/ Model | Avg Inner Error | Avg Leaf Error |
|---------|-------------|----------------|------------|---------------|-----------------|----------------|
| 16 | 781,253 | 781,037 (99.97%) | 12,500,000 | 12,485,054 (99.88%) | 0.02 | 1.76 |
| 32 | 195,315 | 195,234 (99.96%) | 6,250,000 | 6,244,543 (99.91%) | 0.12 | 2.86 |
| 64 | 48,830 | 48,796 (99.93%) | 3,125,000 | 3,122,537 (99.92%) | 0.57 | 4.41 |
| 128 | 12,208 | 12,194 (99.89%) | 1,562,500 | 1,561,217 (99.92%) | 2.40 | 6.63 |
| 256 | 3,053 | 3,049 (99.87%) | 781,250 | 780,603 (99.92%) | 11.63 | 9.94 |

---

## Table 9: Dynamic Operations (Initial: 1M keys, 100K ops each)

### Insert Performance

| Index | Avg (ns) | P50 (ns) | P99 (ns) | Max (ns) | Throughput (Mops/s) |
|-------|----------|----------|----------|----------|---------------------|
| **B-Tree** | 315 | 292 | 1,125 | 51,458 | 3.18 |
| **DA-Tree** | 402 | 208 | 2,208 | 59,584 | 2.49 |

### Delete Performance

| Index | Avg (ns) | P50 (ns) | P99 (ns) | Max (ns) | Throughput (Mops/s) |
|-------|----------|----------|----------|----------|---------------------|
| **B-Tree** | 211 | 209 | 542 | 38,458 | 4.73 |
| **DA-Tree** | 157 | 125 | 541 | 27,916 | **6.37** |

### Mixed Workload (50% Insert, 50% Lookup)

| Index | Avg (ns) | P50 (ns) | P99 (ns) | Max (ns) | Throughput (Mops/s) |
|-------|----------|----------|----------|----------|---------------------|
| **B-Tree** | 245 | 250 | 917 | 32,000 | 4.09 |
| **DA-Tree** | 401 | 209 | 2,209 | 37,083 | 2.49 |

---

## Table 10: DA-Tree Lazy Retraining Statistics (After 100K inserts)

| Metric | Value |
|--------|-------|
| Total nodes | 32,089 (814 inner + 31,275 leaf) |
| Lazy retrains skipped | 115,930 |
| Eager (forced) retrains | 8 |
| Skip ratio | 99.99% |
| Avg histogram bucket error | 1.14 |

**Key Finding**: Lazy retraining is highly effective - only 8 out of 115,938 potential retrains were forced.

---

## Table 11: Correctness Verification Results

| Test | Result |
|------|--------|
| Insert correctness | ✅ PASSED |
| Delete correctness | ✅ PASSED |
| Lookup consistency (DATree vs BTree) | ✅ PASSED |
| Stress test (10K random ops) | ✅ PASSED |
| Final state verification | ✅ PASSED |

---

## Summary: Performance Comparison

### Static Lookup Winners (200M keys)

| Workload | Winner | Throughput |
|----------|--------|------------|
| Random Existing | PGM-Index | 1.16 Mops/s |
| Random Non-Existing | PGM-Index | 1.56 Mops/s |
| Sequential | PGM-Index | 2.68 Mops/s |
| Zipfian | PGM-Index | 4.76 Mops/s |

### Dynamic Operation Winners (1M keys)

| Operation | Winner | Throughput |
|-----------|--------|------------|
| Insert | B-Tree | 3.18 Mops/s |
| Delete | DA-Tree | 6.37 Mops/s |
| Mixed | B-Tree | 4.09 Mops/s |

### Memory Efficiency (200M keys)

| Index | Memory (MB) | Efficiency Rank |
|-------|-------------|-----------------|
| PGM-Index | 1,526 | 1st |
| Binary Search | 1,526 | 1st (tied) |
| DA-Tree | 3,438 | 2nd |
| B-Tree | 6,104 | 3rd |

---

## Key Takeaways

1. **PGM-Index dominates static lookups** across all workload types, achieving 1.5-5x higher throughput than other indexes.

2. **DA-Tree excels at deletes** (6.37 Mops/s vs B-Tree's 4.73 Mops/s) due to in-place modifications.

3. **Lazy retraining works** - 99.99% of model retrains were safely skipped without affecting correctness.

4. **Fan-out 64 is optimal** for DA-Tree on this dataset, balancing tree depth vs node size.

5. **Model usage is near-universal** - 99.9%+ of DA-Tree nodes successfully use learned models.

6. **All correctness tests pass** - DA-Tree produces identical results to B-Tree reference implementation.
