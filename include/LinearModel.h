#pragma once
#include <cstdint>
#include <cstddef>
#include <cmath>
#include <algorithm>

struct LinearModel {
    double slope = 0.0;
    double intercept = 0.0;
    double key_min = 0.0;   // stored for numerically stable prediction
    uint8_t max_error = 0;

    // Train via OLS linear regression on keys[0..n) mapping key -> slot index.
    // Uses shifted keys (key - key_min) for numerical stability.
    // predict(key) = slope * (key - key_min) + intercept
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
            return;
        }

        double x0 = (double)keys[0];
        key_min = x0;

        double sum_x = 0.0, sum_y = 0.0, sum_xy = 0.0, sum_xx = 0.0;
        double dn = (double)n;

        for (size_t i = 0; i < n; i++) {
            double x = (double)keys[i] - x0;
            double y = (double)i;
            sum_x += x;
            sum_y += y;
            sum_xy += x * y;
            sum_xx += x * x;
        }

        double denom = dn * sum_xx - sum_x * sum_x;

        if (denom == 0.0) {
            // All keys identical
            slope = 0.0;
            intercept = (double)(n / 2);
            max_error = (uint8_t)std::min((size_t)255, n / 2);
            return;
        }

        slope = (dn * sum_xy - sum_x * sum_y) / denom;
        intercept = (sum_y - slope * sum_x) / dn;

        // Compute max prediction error
        uint32_t me = 0;
        for (size_t i = 0; i < n; i++) {
            double x = (double)keys[i] - x0;
            double pred = slope * x + intercept;
            uint32_t err = (uint32_t)std::abs(pred - (double)i);
            if (err > me) me = err;
        }
        max_error = (uint8_t)std::min((uint32_t)255, me);
    }

    // Predict the slot index for a given key.
    inline int32_t predict(uint64_t key) const {
        return (int32_t)(slope * ((double)key - key_min) + intercept);
    }
};
