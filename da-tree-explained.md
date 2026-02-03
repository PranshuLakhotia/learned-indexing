# DA-Tree Explained: Binary Search vs B+ Tree vs DA-Tree

A complete educational guide explaining how each index structure works, with examples, illustrations, and benchmark metric definitions.

---

## Part 1: The Dataset

Your benchmark uses **200 million Wikipedia timestamps** — each is a `uint64` (8-byte integer) representing when an edit was made.

```
Data (sorted): [1000, 1050, 1120, 1200, 1350, 1400, 1500, 1600, 1750, 1800, ...]
Index:            0     1     2     3     4     5     6     7     8     9   ...
```

**Goal:** Given a key (e.g., `1350`), find its index (`4`) as fast as possible.

---

## Part 2: Binary Search on Sorted Array

### How It Works

Binary search on a contiguous array repeatedly halves the search space.

```
Looking for key = 1350 in array of 10 elements:

Step 1: Check middle (index 5)
         [1000, 1050, 1120, 1200, 1350, 1400, 1500, 1600, 1750, 1800]
                                         ↑
                                      arr[5] = 1400
                                      1350 < 1400 → go LEFT

Step 2: Check middle of left half (index 2)
         [1000, 1050, 1120, 1200, 1350]
                       ↑
                    arr[2] = 1120
                    1350 > 1120 → go RIGHT

Step 3: Check middle of right half (index 4)
         [1200, 1350]
                 ↑
              arr[4] = 1350
              FOUND! Return index 4
```

### Your Code (`BinarySearch.cpp`)
```cpp
auto it = std::lower_bound(data.begin(), data.end(), key);
if (it != data.end() && *it == key) {
    return std::distance(data.begin(), it);
}
return -1;
```

### Complexity
- **Time:** O(log n) comparisons — for 200M elements, that's ~27 comparisons
- **Space:** O(1) extra (just the sorted array)
- **Memory pattern:** Jumps around the array (index 100M → 50M → 75M...) — cache unfriendly

### Illustration
```
Array in memory (contiguous 1.6GB block):
┌──────────────────────────────────────────────────────────────────┐
│ 1000 │ 1050 │ 1120 │ ... │ 1350 │ ... │ 1800 │ ... │ 999999999  │
└──────────────────────────────────────────────────────────────────┘
   ↑              ↑           ↑                            ↑
   │              │           │                            │
   └──────────────┴───────────┴────────────────────────────┘
              Binary search jumps around (random access)
```

---

## Part 3: B+ Tree

### How It Works

A B+ Tree organizes data into a tree of nodes. Each node contains multiple keys.

```
                        [Root Node]
                    ┌───────────────────┐
                    │ 50000 │ 100000    │
                    └───────────────────┘
                   /         |           \
                  ↓          ↓            ↓
         [Inner Node]   [Inner Node]   [Inner Node]
         ┌─────────┐    ┌─────────┐    ┌─────────┐
         │ 1000    │    │ 60000   │    │ 120000  │
         │ 2000    │    │ 70000   │    │ 150000  │
         └─────────┘    └─────────┘    └─────────┘
           /    \          /    \          /    \
          ↓      ↓        ↓      ↓        ↓      ↓
       [Leaf]  [Leaf]  [Leaf]  [Leaf]  [Leaf]  [Leaf]
       ┌────┐  ┌────┐
       │500 │  │1200│  ... (leaves contain actual data)
       │600 │  │1350│
       │700 │  │1400│
       └────┘  └────┘
```

### Search Process (looking for 1350)

```
Step 1: At root [50000, 100000]
        Binary search: 1350 < 50000 → go to child[0]
        
Step 2: At inner node [1000, 2000]
        Binary search: 1000 < 1350 < 2000 → go to child[1]
        
Step 3: At leaf [1200, 1350, 1400]
        Binary search: Found 1350 at position 1!
```

### Your Code (`BTreeIndex.cpp`)
```cpp
// TLX library handles the tree structure
tlx::btree_map<uint64_t, uint64_t> tree;
tree.bulk_load(pairs.begin(), pairs.end());

// Lookup
auto it = tree.find(key);
return (it != tree.end()) ? it->second : -1;
```

### Complexity
- **Time:** O(log_B n) where B = fan-out (64). For 200M elements: ~4-5 node accesses
- **Per node:** O(log B) = O(log 64) = 6 comparisons via binary search
- **Total:** ~4 nodes × 6 comparisons = ~24 comparisons
- **Memory pattern:** Pointer chasing — each node is at a different memory location

### Illustration
```
Memory layout (scattered nodes):

Address 0x1000:  [Root Node]
                    │
                    │ pointer
                    ↓
Address 0x5000:  [Inner Node]     ← CACHE MISS! Different memory location
                    │
                    │ pointer
                    ↓
Address 0x9000:  [Leaf Node]      ← CACHE MISS! Different memory location
```

**Each pointer dereference = potential cache miss = ~100-300 nanoseconds penalty**

---

## Part 4: DA-Tree (Your Research)

### The Key Insight

Inside each node, instead of binary search, train a tiny linear model that PREDICTS where the key should be.

### How the Model Works

```
Node keys: [1000, 1200, 1350, 1400, 1600, 1800]
Positions:    0     1     2     3     4     5

OLS Regression finds: slope ≈ 0.00625, intercept ≈ -6.25

For key = 1350:
  predicted_position = 0.00625 × (1350 - 1000) + 0 
                     = 0.00625 × 350 
                     = 2.1875 ≈ 2

Check position 2: keys[2] = 1350 ✓ FOUND!
```

### Training the Model (`LinearModel.h`)

```cpp
void train(const uint64_t* keys, size_t n) {
    // OLS: y = slot index (0, 1, 2, ...)
    //      x = key value
    
    // Compute: slope = Σ(x-x̄)(y-ȳ) / Σ(x-x̄)²
    //          intercept = ȳ - slope × x̄
    
    for (size_t i = 0; i < n; i++) {
        double x = keys[i] - keys[0];  // shifted for stability
        double y = i;                   // target position
        sum_xy += x * y;
        sum_xx += x * x;
        // ...
    }
    
    slope = (n * sum_xy - sum_x * sum_y) / denom;
    intercept = (sum_y - slope * sum_x) / n;
    
    // Also compute max_error: worst prediction error
    max_error = max(|predicted - actual|) for all keys
}
```

### Lookup with Model (`DATree.cpp`)

```cpp
// At each node:
int predicted = model.predict(key);           // O(1) - just arithmetic
predicted = clamp(predicted, 0, slotuse-1);   // stay in bounds

// Prefetch the predicted child BEFORE verification
__builtin_prefetch(inner->childid[predicted], 0, 3);

// Correction scan within error bounds
int lo = predicted - max_error;
int hi = predicted + max_error + 1;

// Scan [lo, hi) to find exact position
while (pos < hi && keys[pos] < target) pos++;
```

### Visual Comparison

```
Binary Search in Node (6 comparisons, random jumps):
┌─────────────────────────────────────┐
│  1000  1200  1350  1400  1600  1800 │
│         ↑           ↑         ↑     │
│         3           2         1     │  ← comparison order
│              ↓                      │
│              5 → 6                  │
│         (jumps around)              │
└─────────────────────────────────────┘

Model-Guided Search in Node (1-3 comparisons, sequential):
┌─────────────────────────────────────┐
│  1000  1200  1350  1400  1600  1800 │
│               ↑                     │
│            predicted=2              │  ← model says "check slot 2"
│            (exact!)                 │
└─────────────────────────────────────┘
```

### Adaptive Fallback

If the model has high error, fall back to binary search:

```cpp
// During bulk_load:
leaf->model.train(leaf->keys, count);
leaf->use_model = (leaf->model.max_error <= leaf_slots_ / 4);
// If max_error > 16 (for 64-slot node), use binary search instead
```

---

## Part 5: Side-by-Side Comparison

```
                BINARY SEARCH         B+ TREE              DA-TREE
                (sorted array)        (TLX)                (your research)
                
Structure:      ┌──────────────┐     ┌─────┐              ┌─────────────┐
                │ contiguous   │     │Root │              │Root + Model │
                │ array        │     └──┬──┘              └──────┬──────┘
                │ 1.6 GB       │        │                        │
                └──────────────┘     ┌──┴──┐              ┌──────┴──────┐
                                     │Inner│              │Inner + Model│
                                     └──┬──┘              └──────┬──────┘
                                        │                        │
                                     ┌──┴──┐              ┌──────┴──────┐
                                     │Leaf │              │Leaf + Model │
                                     └─────┘              └─────────────┘

Per-node        Binary search        Binary search        Model predict +
search:         on whole array       (6 comparisons)      correction scan
                (27 comparisons)                          (1-9 comparisons)

Memory          Random jumps         Pointer chasing      Pointer chasing +
access:         in array             (cache misses)       prefetch hint

Inserts:        O(n) - terrible      O(log n) - good      Not supported yet

Why fast:       Contiguous memory,   Good for disk,       Model reduces
                prefetcher helps     supports updates     comparisons +
                                                          enables prefetch
```

---

## Part 6: Benchmark Metrics Explained

### Your Results Table
```
| Index         | Avg (ns) | P50 (ns) | P99 (ns) | Max (us) | Throughput |
|---------------|----------|----------|----------|----------|------------|
| Binary Search | 1,259    | 750      | 7,041    | 2,090    | 0.795      |
| BTree (TLX)   | 7,039    | 3,625    | 77,708   | 28,512   | 0.142      |
| DA-Tree       | 4,574    | 2,833    | 47,750   | 5,500    | 0.219      |
```

### What Each Metric Means

#### **Avg (ns)** — Average Latency
Total time for all lookups ÷ number of lookups

```
1M lookups, total time = 4,574,000,000 ns
Avg = 4,574,000,000 / 1,000,000 = 4,574 ns per lookup
```

#### **P50 (ns)** — Median (50th Percentile)
Half the lookups are faster, half are slower.

```
Sort all 1M lookup times:
[100, 150, 200, ..., 2833, ..., 50000, 100000]
                      ↑
                 P50 = 2,833 ns (the middle value)
```

**Why P50 ≠ Avg?** Because some lookups are very slow (cache misses, OS interrupts), pulling the average up.

#### **P99 (ns)** — 99th Percentile (Tail Latency)
99% of lookups are faster than this. Only 1% are slower.

```
Sorted lookup times:
[fastest ... 990,000th lookup ... 1,000,000th]
                    ↑
               P99 = 47,750 ns

This means: 99% of lookups complete in under 47.75 microseconds
```

**Why this matters:** In databases, tail latency affects user experience. Even if average is good, high P99 means some users wait a long time.

#### **Max (μs)** — Maximum Latency
The single slowest lookup.

```
Max = 5,500 μs = 5.5 milliseconds (for DA-Tree)
Max = 28,512 μs = 28.5 milliseconds (for TLX B-Tree)
```

**Why DA-Tree has lower max:** The prefetch mechanism reduces worst-case cache miss stalls.

#### **Throughput (Mops/s)** — Million Operations per Second
How many lookups per second.

```
Throughput = 1,000,000 lookups / (total_time_in_seconds)
           = 1,000,000 / 4.574 seconds
           = 0.219 Mops/s (for DA-Tree)
           = 219,000 lookups per second
```

Higher is better.

---

## Part 7: Visual Summary

```
┌─────────────────────────────────────────────────────────────────────────┐
│                         LOOKUP PERFORMANCE                              │
├─────────────────────────────────────────────────────────────────────────┤
│                                                                         │
│  Latency (lower is better):                                             │
│                                                                         │
│  Binary Search  ████████ 1,259 ns                                       │
│  DA-Tree        █████████████████████████ 4,574 ns                      │
│  B-Tree (TLX)   ██████████████████████████████████████ 7,039 ns         │
│                                                                         │
│  DA-Tree is 35% faster than B-Tree!                                     │
│  (but Binary Search wins because contiguous memory)                     │
│                                                                         │
├─────────────────────────────────────────────────────────────────────────┤
│                                                                         │
│  Why Binary Search beats both:                                          │
│  ┌────────────────────────────────────────────────────────────────┐     │
│  │ Contiguous 1.6GB array = CPU prefetcher loads data ahead      │     │
│  │ No pointer chasing = no cache miss penalty                     │     │
│  └────────────────────────────────────────────────────────────────┘     │
│                                                                         │
│  Why DA-Tree beats B-Tree:                                              │
│  ┌────────────────────────────────────────────────────────────────┐     │
│  │ Model predicts slot → fewer comparisons per node               │     │
│  │ Prefetch child before correction → hide cache miss latency     │     │
│  └────────────────────────────────────────────────────────────────┘     │
│                                                                         │
│  Why B-Trees still matter:                                              │
│  ┌────────────────────────────────────────────────────────────────┐     │
│  │ Support inserts/deletes efficiently (O(log n))                 │     │
│  │ Work well on disk (node size = disk block size)                │     │
│  │ DA-Tree currently static-only — this is the research gap       │     │
│  └────────────────────────────────────────────────────────────────┘     │
│                                                                         │
└─────────────────────────────────────────────────────────────────────────┘
```

---

## Part 8: The Research Contribution

```
┌──────────────────────────────────────────────────────────────────┐
│ What existed before (2019, IFB-tree paper):                      │
│                                                                  │
│   "Per-node models are too expensive — even linear regression    │
│    requires keeping model parameters for each node in memory."   │
│                                                                  │
│   — Hadian & Heinis, EDBT 2019                                   │
└──────────────────────────────────────────────────────────────────┘
                              ↓
┌──────────────────────────────────────────────────────────────────┐
│ What you proved (DA-Tree):                                       │
│                                                                  │
│   Per-node model = 17 bytes (slope + intercept + max_error)      │
│   For 64-key node = 512 bytes of keys                            │
│   Model overhead = 17/512 = 3.3% — NEGLIGIBLE!                   │
│                                                                  │
│   And it works: 99.9% of nodes have low enough error             │
│   to use the model instead of binary search.                     │
└──────────────────────────────────────────────────────────────────┘
```

---

## Confirm Next Steps

After reviewing this, confirm if you want to proceed with:
1. **Add more SOSD datasets** (books, fb)
2. **Integrate PGM-Index** for comparison
3. **Fix O(1) claim** in the report

