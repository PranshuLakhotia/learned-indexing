# Benchmark Results - Learned Indexing Project (With ALEX)

**Dataset**: Wikipedia Timestamps (200M uint64 keys, ~1.6GB)  
**Test Machine**: macOS (Apple Silicon via sse2neon)  
**Date**: February 3, 2026  
**Lookups per workload**: 1,000,000

---

## Table 1: Index Build Statistics

| Index | Build Time (ms) | Memory (MB) | Additional Info |
|-------|-----------------|-------------|-----------------|
| **Binary Search** | 0 | 1,526 | No index structure needed |
| **B-Tree (TLX)** | 5,528 | 6,104 | Standard B-tree |
| **DA-Tree** | 3,172 | 3,438 | Distribution-Aware Tree |
| **PGM-Index** | 2,485 | 1,526 | Fastest build time |
| **ALEX** | 68,448 | 4,400 | Adaptive Learned Index |

**Key Observations**:
- ALEX build time is significantly higher (68s) compared to others (<6s), likely due to cost model training and unoptimized ARM patching.

---

## Table 2: Lookup Performance - Random Existing Keys

| Index | Avg (ns) | P50 (ns) | P99 (ns) | Max (ns) | Throughput (Mops/s) |
|-------|----------|----------|----------|----------|---------------------|
| **Binary Search** | 641 | 584 | 1,041 | 44,958 | 1.56 |
| **B-Tree** | 3,985 | 2,917 | 29,833 | 2,986,880 | 0.25 |
| **DA-Tree** | 3,664 | 2,625 | 29,708 | 976,958 | 0.27 |
| **PGM-Index** | 207 | 167 | 459 | 45,833 | **4.83** |
| **ALEX** | 7,776 | 4,583 | 96,042 | 10,721,000 | 0.13 |

**Winner**: PGM-Index (4.83 Mops/s)

---

## Table 3: Lookup Performance - Random Non-Existing Keys

| Index | Avg (ns) | P50 (ns) | P99 (ns) | Max (ns) | Throughput (Mops/s) |
|-------|----------|----------|----------|----------|---------------------|
| **Binary Search** | 565 | 500 | 1,542 | 126,833 | 1.77 |
| **B-Tree** | 2,014 | 542 | 21,125 | 1,048,040 | 0.50 |
| **DA-Tree** | 1,715 | 417 | 20,250 | 1,113,120 | 0.58 |
| **PGM-Index** | 208 | 167 | 584 | 35,250 | **4.81** |
| **ALEX** | 2,918 | 416 | 45,708 | 1,347,290 | 0.34 |

**Winner**: PGM-Index (4.81 Mops/s)

---

## Table 4: Lookup Performance - Sequential Access

| Index | Avg (ns) | P50 (ns) | P99 (ns) | Max (ns) | Throughput (Mops/s) |
|-------|----------|----------|----------|----------|---------------------|
| **Binary Search** | 288 | 209 | 958 | 28,375 | 3.47 |
| **B-Tree** | 1,258 | 125 | 6,959 | 4,427,500 | 0.80 |
| **DA-Tree** | 1,187 | 166 | 6,667 | 4,572,000 | 0.84 |
| **PGM-Index** | 167 | 125 | 334 | 21,542 | **5.98** |
| **ALEX** | 1,439 | 83 | 9,000 | 3,690,830 | 0.70 |

**Winner**: PGM-Index (5.98 Mops/s)

---

## Table 5: Lookup Performance - Zipfian (Skewed) Access

| Index | Avg (ns) | P50 (ns) | P99 (ns) | Max (ns) | Throughput (Mops/s) |
|-------|----------|----------|----------|----------|---------------------|
| **Binary Search** | 360 | 125 | 1,666 | 31,875 | 2.78 |
| **B-Tree** | 919 | 209 | 7,292 | 4,540,830 | 1.09 |
| **DA-Tree** | 1,006 | 167 | 7,209 | 4,556,670 | 0.99 |
| **PGM-Index** | 142 | 83 | 458 | 18,625 | **7.03** |
| **ALEX** | 1,280 | 125 | 12,625 | 1,005,790 | 0.78 |

**Winner**: PGM-Index (7.03 Mops/s)

---

## Table 9: Dynamic Operations (Initial: 1M keys, 100K ops each)

### Insert Performance

| Index | Avg (ns) | P50 (ns) | P99 (ns) | Max (ns) | Throughput (Mops/s) |
|-------|----------|----------|----------|----------|---------------------|
| **B-Tree** | 349 | 333 | 1,292 | 41,459 | 2.87 |
| **DA-Tree** | 491 | 250 | 2,708 | 50,250 | 2.04 |
| **ALEX** | 130 | 125 | 416 | 18,792 | **7.69** |

### Delete Performance

| Index | Avg (ns) | P50 (ns) | P99 (ns) | Max (ns) | Throughput (Mops/s) |
|-------|----------|----------|----------|----------|---------------------|
| **B-Tree** | 241 | 250 | 500 | 13,375 | 4.15 |
| **DA-Tree** | 174 | 166 | 500 | 42,375 | 5.74 |
| **ALEX** | 69 | 42 | 250 | 25,458 | **14.40** |

### Mixed Workload (50% Insert, 50% Lookup)

| Index | Avg (ns) | P50 (ns) | P99 (ns) | Max (ns) | Throughput (Mops/s) |
|-------|----------|----------|----------|----------|---------------------|
| **B-Tree** | 248 | 250 | 750 | 51,208 | 4.03 |
| **DA-Tree** | 462 | 209 | 2,791 | 45,417 | 2.17 |
| **ALEX** | 94 | 83 | 333 | 37,209 | **10.62** |

---

## Summary: Performance Comparison

### Static Lookup Winners (200M keys) -> **PGM-Index**
PGM-Index dominates all static read-only workloads.

### Dynamic Operation Winners (1M keys) -> **ALEX**
ALEX is the overwhelming winner for dynamic workloads (Insert/Delete), achieving **2-3x higher throughput** than B-Tree and DA-Tree.
- **Insert**: 7.69 Mops/s (vs 2.87 for B-Tree)
- **Delete**: 14.4 Mops/s (vs 5.74 for DA-Tree)
- **Mixed**: 10.6 Mops/s (vs 4.03 for B-Tree)

This highlights that while ALEX may have high build times and slower static lookups on this architecture (potentially due to ARM emulation overhead), its **dynamic adaptive structure** makes it exceptionally fast for updates.
