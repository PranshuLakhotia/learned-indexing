#pragma once
#include <cstdint>
#include <cstddef>
#include <cmath>
#include <algorithm>

// ---------------------------------------------------------------------------
// Histogram-based error bounds (Contribution 3).
// Divides a node's key range into NUM_BUCKETS regions and tracks the maximum
// prediction error within each region.  This allows model_search to use a
// tighter, per-region bound instead of the global max_error, reducing the
// correction-search window for the majority of queries.
//
// Memory cost: NUM_BUCKETS bytes per node (8 bytes at the default setting).
// ---------------------------------------------------------------------------
struct HistogramErrorBounds {
    static constexpr int NUM_BUCKETS = 8;

    uint8_t bucket_errors[NUM_BUCKETS] = {};  // max |pred - actual| per bucket
    uint64_t key_min = 0;
    uint64_t key_max = 0;

    // Train the histogram from a position model that has already been fitted.
    // keys[0..n) must be sorted.  For each key we compute the prediction error
    // of `model`, assign the key to a bucket by its position in [key_min,
    // key_max], and track the per-bucket maximum error.
    void train(const uint64_t* keys, size_t n, const struct LinearModel& model);

    // Return the error bound for a single query key.  O(1) -- one division,
    // one array lookup.
    inline uint8_t get_error_bound(uint64_t key) const {
        if (key_max == key_min) return bucket_errors[0];
        int bucket = (int)((uint64_t)(key - key_min) * NUM_BUCKETS
                           / (key_max - key_min));
        if (bucket >= NUM_BUCKETS) bucket = NUM_BUCKETS - 1;
        if (bucket < 0) bucket = 0;
        return bucket_errors[bucket];
    }
};

// ---------------------------------------------------------------------------
// Per-node linear model trained via closed-form OLS regression.
//
//   predict(key) = slope * (key - key_min) + intercept
//
// The model maps sorted keys to their slot indices [0, n).  Training is O(n)
// where n is the number of keys in the node (typically 16-256).
//
// Fields:
//   slope, intercept  -- regression coefficients
//   key_min           -- shift term for numerical stability
//   max_error         -- global worst-case |pred - actual|, capped at 255
//   error_bounds      -- per-region histogram for tighter search windows
// ---------------------------------------------------------------------------
struct LinearModel {
    double slope = 0.0;
    double intercept = 0.0;
    double key_min = 0.0;
    uint8_t max_error = 0;

    // Contribution 3: per-region error histogram.
    HistogramErrorBounds error_bounds;

    // Train via OLS linear regression on keys[0..n) mapping key -> slot index.
    void train(const uint64_t* keys, size_t n) {
        if (n == 0) {
            slope = 0.0;
            intercept = 0.0;
            key_min = 0.0;
            max_error = 0;
            return;
        }
        if (n == 1) {
            slope = 0.0;
            intercept = 0.0;
            key_min = (double)keys[0];
            max_error = 0;
            error_bounds.key_min = keys[0];
            error_bounds.key_max = keys[0];
            for (int b = 0; b < HistogramErrorBounds::NUM_BUCKETS; b++)
                error_bounds.bucket_errors[b] = 0;
            return;
        }

        double x0 = (double)keys[0];
        key_min = x0;

        // Phase 1: Use long double accumulators for uint64 precision (ALEX-style)
        long double sum_x = 0.0L, sum_y = 0.0L, sum_xy = 0.0L, sum_xx = 0.0L;
        long double dn = (long double)n;

        for (size_t i = 0; i < n; i++) {
            long double x = (long double)keys[i] - (long double)x0;
            long double y = (long double)i;
            sum_x += x;
            sum_y += y;
            sum_xy += x * y;
            sum_xx += x * x;
        }

        long double denom = dn * sum_xx - sum_x * sum_x;

        if (denom == 0.0L) {
            // All keys identical
            slope = 0.0;
            intercept = (double)(n / 2);
            max_error = (uint8_t)std::min((size_t)255, n / 2);
            error_bounds.train(keys, n, *this);
            return;
        }

        slope = (double)((dn * sum_xy - sum_x * sum_y) / denom);
        intercept = (double)((sum_y - (long double)slope * sum_x) / dn);

        // Compute global max prediction error.
        uint32_t me = 0;
        for (size_t i = 0; i < n; i++) {
            double x = (double)keys[i] - x0;
            double pred = slope * x + intercept;
            uint32_t err = (uint32_t)std::abs(pred - (double)i);
            if (err > me) me = err;
        }
        max_error = (uint8_t)std::min((uint32_t)255, me);

        // Train the per-region error histogram (Contribution 3).
        error_bounds.train(keys, n, *this);
    }

    // Predict the slot index for a given key.
    inline int32_t predict(uint64_t key) const {
        return (int32_t)(slope * ((double)key - key_min) + intercept);
    }

    // -----------------------------------------------------------------------
    // Contribution 1 helper: compute the max prediction error that an OLS
    // model *would* have on keys[0..n), without actually storing the model.
    // Used by the optimal-split search to evaluate candidate partitions
    // cheaply.  Returns UINT32_MAX on degenerate inputs.
    // -----------------------------------------------------------------------
    static uint32_t compute_error_for_range(const uint64_t* keys, size_t n) {
        if (n <= 1) return 0;

        long double x0 = (long double)keys[0];
        // Phase 1: Use long double accumulators for uint64 precision
        long double sum_x = 0.0L, sum_y = 0.0L, sum_xy = 0.0L, sum_xx = 0.0L;
        long double dn = (long double)n;

        for (size_t i = 0; i < n; i++) {
            long double x = (long double)keys[i] - x0;
            long double y = (long double)i;
            sum_x += x;
            sum_y += y;
            sum_xy += x * y;
            sum_xx += x * x;
        }

        long double denom = dn * sum_xx - sum_x * sum_x;
        if (denom == 0.0L) return (uint32_t)(n / 2);

        long double s = (dn * sum_xy - sum_x * sum_y) / denom;
        long double b = (sum_y - s * sum_x) / dn;

        uint32_t me = 0;
        for (size_t i = 0; i < n; i++) {
            long double x = (long double)keys[i] - x0;
            double pred = (double)(s * x + b);
            uint32_t err = (uint32_t)std::abs(pred - (double)i);
            if (err > me) me = err;
        }
        return me;
    }
};

// ---------------------------------------------------------------------------
// HistogramErrorBounds::train  (defined out-of-line because it depends on
// the full LinearModel definition)
// ---------------------------------------------------------------------------
inline void HistogramErrorBounds::train(const uint64_t* keys, size_t n,
                                        const LinearModel& model) {
    for (int b = 0; b < NUM_BUCKETS; b++) bucket_errors[b] = 0;

    if (n == 0) {
        key_min = key_max = 0;
        return;
    }

    key_min = keys[0];
    key_max = keys[n - 1];

    if (key_min == key_max) {
        // Degenerate: all keys equal.  Single-bucket fallback.
        bucket_errors[0] = model.max_error;
        return;
    }

    uint64_t range = key_max - key_min;
    for (size_t i = 0; i < n; i++) {
        int bucket = (int)((uint64_t)(keys[i] - key_min) * NUM_BUCKETS / range);
        if (bucket >= NUM_BUCKETS) bucket = NUM_BUCKETS - 1;

        int32_t pred = model.predict(keys[i]);
        uint32_t err = (uint32_t)std::abs(pred - (int32_t)i);
        uint8_t capped = (uint8_t)std::min((uint32_t)255, err);
        if (capped > bucket_errors[bucket]) {
            bucket_errors[bucket] = capped;
        }
    }
}
