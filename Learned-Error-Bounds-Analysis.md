# Learned Error Bounds: Deep Technical Analysis

## Your Proposal: Fine-tune a Pre-trained Model

**Your idea**: Use an existing ML model (neural network), fine-tune it for error prediction.

**I respectfully disagree.** Here's why this is problematic for learned indexes:

---

## Why Neural Networks Don't Work Here

### 1. **Latency Disaster**

| Model Type | Prediction Time | Problem |
|------------|-----------------|---------|
| Linear model | 1-5 ns | ✅ What we have now |
| Small Neural Net (2 layers, 8 neurons) | 100-500 ns | ❌ 100x slower |
| Fine-tuned BERT/GPT-style | 1,000,000+ ns | ❌ Completely unusable |

The entire point of learned indexes is **O(1) sub-10ns prediction**. Adding a neural network defeats the purpose.

### 2. **Memory Explosion**

```
Current per-node model:  ~24 bytes (slope, intercept, error, key_min)
Small neural network:    ~10 KB (weights for 2 layers)
Fine-tuned model:        ~10-100 MB (even compressed)

For 10,000 nodes: 
  - Linear models: 240 KB
  - Neural networks: 100 MB
  - Fine-tuned: 1+ TB  ← Absurd
```

### 3. **Training Complexity**

| Training Method | Time per Node | Requirement |
|-----------------|---------------|-------------|
| OLS (closed-form) | 1 μs | Just data |
| Gradient descent | 10-100 ms | Iterations, hyperparameters |
| Fine-tuning | 1+ hours | GPU, large dataset |

DA-Tree retrains on **every insert**. We need μs training, not hours.

### 4. **Overfitting on Small Data**

Each node has only 64 keys. Neural networks need thousands of examples to generalize. With 64 points:
- Linear model: Perfect fit for linear data
- Neural network: Overfits, memorizes noise, poor generalization

---

## Better Approaches (What Actually Works)

### Approach A: Second Linear Model (Recommended)

Train a **simple linear model** that predicts error as a function of key:

```
Position prediction: pos = slope_p × key + intercept_p
Error prediction:    err = slope_e × key + intercept_e
```

**Why it works:**
- Error often correlates with key value (boundary keys have higher error)
- Same O(1) prediction time
- Same O(n) training time
- Adds only 16 bytes per node

```cpp
struct SmartBoundsModel {
    double slope_pos, intercept_pos;     // Position model
    double slope_err, intercept_err;     // Error model (NEW)
    
    int predict_range(uint64_t key, int max_slot) {
        int pos = (int)(slope_pos * key + intercept_pos);
        int expected_err = std::max(1, (int)(slope_err * key + intercept_err));
        return {pos - expected_err, pos + expected_err + 1};
    }
};
```

---

### Approach B: Histogram-Based Error Tracking

Divide key range into buckets, track max error per bucket:

```cpp
struct HistogramErrorModel {
    static const int NUM_BUCKETS = 8;
    uint8_t bucket_errors[NUM_BUCKETS];  // Max error per bucket
    uint64_t key_min, key_max;
    
    void train(const uint64_t* keys, size_t n, const LinearModel& pos_model) {
        uint64_t range = key_max - key_min;
        
        for (size_t i = 0; i < n; i++) {
            int bucket = (keys[i] - key_min) * NUM_BUCKETS / range;
            int error = std::abs(pos_model.predict(keys[i]) - (int)i);
            bucket_errors[bucket] = std::max(bucket_errors[bucket], (uint8_t)error);
        }
    }
    
    int get_error_bound(uint64_t key) {
        int bucket = (key - key_min) * NUM_BUCKETS / (key_max - key_min);
        return bucket_errors[bucket];  // O(1) lookup
    }
};
// Memory: Only 8 extra bytes per node!
```

**Why it works:**
- Different key regions have different error patterns
- O(1) lookup with just array indexing
- Minimal memory (8 bytes for 8 buckets)

---

### Approach C: Position-Based Error (Simplest)

Error often correlates with **position in node**, not key value:

```
Observation: Keys near boundaries (pos 0 or pos 63) often have higher error
             Keys in middle (pos 32) have lower error
```

```cpp
struct PositionBasedError {
    uint8_t boundary_error;  // Error at pos 0 and pos n-1
    uint8_t middle_error;    // Error at pos n/2
    
    int get_error_bound(int predicted_pos, int n) {
        // Interpolate based on distance from center
        int dist_from_center = std::abs(predicted_pos - n/2);
        float alpha = (float)dist_from_center / (n/2);
        return (int)(middle_error * (1-alpha) + boundary_error * alpha);
    }
};
// Memory: Only 2 extra bytes per node!
```

---

## Comparison of Approaches

| Approach | Memory/Node | Prediction | Accuracy | Complexity |
|----------|-------------|------------|----------|------------|
| Fixed max_error (current) | 1 byte | O(1) | Poor | Trivial |
| Neural network (your idea) | 10+ KB | O(100+) | Good | Very High |
| **Second linear model** | 16 bytes | O(1) | Good | Low |
| **Histogram error** | 8 bytes | O(1) | Very Good | Low |
| **Position-based** | 2 bytes | O(1) | Moderate | Trivial |

---

## My Recommendation

**Start with Approach B (Histogram-Based)**:
1. Best accuracy-to-complexity ratio
2. Only 8 bytes overhead
3. Captures error variation across key range
4. O(1) lookup and O(n) training

If that's not accurate enough, combine with Approach A (second linear model) for error-key correlation.

---

## Why "Pre-trained Model" Fails Conceptually

The fundamental issue: **there is no generalizable error pattern across datasets**.

- Wikipedia timestamps: Errors peak at night hours
- User IDs: Errors peak at registration bursts  
- Random data: Uniform errors

A pre-trained model would need to be trained on YOUR specific data distribution. At that point, you're just training from scratch anyway—and a simple linear/histogram model does this in microseconds.

**The learned index literature agrees**: ALEX, PGM, LIPP all use simple linear models. The Kraska 2018 paper's neural networks were abandoned because they're too slow. The field has converged on "simple models, trained per-node."
