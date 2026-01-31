#include "Benchmark.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <numeric>
#include <random>

namespace Benchmark {

// Zipfian distribution helper
static std::vector<uint64_t> generate_zipfian_indices(size_t n, size_t max_idx, double skew, uint64_t seed) {
    std::mt19937_64 rng(seed);

    // Precompute harmonic numbers
    double harmonic = 0.0;
    std::vector<double> cumulative(max_idx);
    for (size_t i = 0; i < max_idx; i++) {
        harmonic += 1.0 / std::pow((double)(i + 1), skew);
        cumulative[i] = harmonic;
    }

    std::uniform_real_distribution<double> dist(0.0, harmonic);
    std::vector<uint64_t> indices(n);
    for (size_t i = 0; i < n; i++) {
        double val = dist(rng);
        // Binary search for the rank
        auto it = std::lower_bound(cumulative.begin(), cumulative.end(), val);
        indices[i] = (uint64_t)std::distance(cumulative.begin(), it);
    }
    return indices;
}

std::vector<uint64_t> generate_workload(
    const std::vector<uint64_t>& data,
    WorkloadType type,
    size_t num_keys,
    uint64_t seed)
{
    std::vector<uint64_t> keys;
    keys.reserve(num_keys);
    std::mt19937_64 rng(seed);

    switch (type) {
    case WorkloadType::RANDOM_EXISTING: {
        std::uniform_int_distribution<size_t> dist(0, data.size() - 1);
        for (size_t i = 0; i < num_keys; i++) {
            keys.push_back(data[dist(rng)]);
        }
        break;
    }
    case WorkloadType::RANDOM_NON_EXISTING: {
        std::uniform_int_distribution<uint64_t> dist(data.front(), data.back());
        for (size_t i = 0; i < num_keys; i++) {
            // Add 1 to random existing keys to get likely-non-existing keys
            uint64_t candidate = dist(rng);
            if (!std::binary_search(data.begin(), data.end(), candidate)) {
                keys.push_back(candidate);
            } else {
                // Offset slightly to miss
                keys.push_back(candidate + 1);
            }
            if (keys.size() >= num_keys) break;
        }
        // Fill remainder if needed
        while (keys.size() < num_keys) {
            keys.push_back(data.back() + keys.size() + 1);
        }
        break;
    }
    case WorkloadType::SEQUENTIAL: {
        size_t step = data.size() / num_keys;
        if (step == 0) step = 1;
        for (size_t i = 0; i < num_keys && i * step < data.size(); i++) {
            keys.push_back(data[i * step]);
        }
        // Pad if needed
        while (keys.size() < num_keys) {
            keys.push_back(data[keys.size() % data.size()]);
        }
        break;
    }
    case WorkloadType::ZIPFIAN: {
        // Use a subset of data size for Zipfian generation to keep it tractable
        size_t zipf_max = std::min(data.size(), (size_t)10000000);
        auto indices = generate_zipfian_indices(num_keys, zipf_max, 1.0, seed);
        // Map Zipfian ranks to evenly spaced positions in data
        double scale = (double)(data.size() - 1) / (double)(zipf_max - 1);
        for (size_t i = 0; i < num_keys; i++) {
            size_t idx = (size_t)(indices[i] * scale);
            if (idx >= data.size()) idx = data.size() - 1;
            keys.push_back(data[idx]);
        }
        break;
    }
    }
    return keys;
}

BenchmarkResult run(
    const std::string& index_name,
    const std::vector<uint64_t>& keys,
    std::function<int64_t(uint64_t)> lookup_fn,
    double build_time_ms,
    size_t memory_bytes,
    int warmup_rounds,
    int timed_rounds)
{
    size_t n = keys.size();

    // Warmup
    for (int r = 0; r < warmup_rounds; r++) {
        volatile int64_t sink = 0;
        for (size_t i = 0; i < n; i++) {
            sink = lookup_fn(keys[i]);
        }
        (void)sink;
    }

    // Timed runs: collect per-key latencies for each round
    std::vector<BenchmarkResult> round_results;

    for (int r = 0; r < timed_rounds; r++) {
        std::vector<double> latencies(n);

        auto round_start = std::chrono::high_resolution_clock::now();
        for (size_t i = 0; i < n; i++) {
            auto t0 = std::chrono::high_resolution_clock::now();
            volatile int64_t result = lookup_fn(keys[i]);
            (void)result;
            auto t1 = std::chrono::high_resolution_clock::now();
            latencies[i] = std::chrono::duration<double, std::nano>(t1 - t0).count();
        }
        auto round_end = std::chrono::high_resolution_clock::now();

        std::sort(latencies.begin(), latencies.end());

        double total_ns = std::chrono::duration<double, std::nano>(round_end - round_start).count();

        BenchmarkResult res;
        res.index_name = index_name;
        res.build_time_ms = build_time_ms;
        res.memory_bytes = memory_bytes;
        res.num_lookups = n;
        res.avg_latency_ns = total_ns / (double)n;
        res.p50_latency_ns = latencies[n / 2];
        res.p99_latency_ns = latencies[(size_t)(n * 0.99)];
        res.max_latency_ns = latencies[n - 1];
        res.throughput_ops_sec = (double)n / (total_ns * 1e-9);

        round_results.push_back(res);
    }

    // Return median run by avg_latency
    std::sort(round_results.begin(), round_results.end(),
              [](const BenchmarkResult& a, const BenchmarkResult& b) {
                  return a.avg_latency_ns < b.avg_latency_ns;
              });

    return round_results[timed_rounds / 2];
}

void print_result(const BenchmarkResult& r) {
    std::cout << "=== " << r.index_name << " ===\n";
    std::cout << "  Build time:    " << r.build_time_ms << " ms\n";
    std::cout << "  Memory:        " << r.memory_bytes / (1024.0 * 1024.0) << " MB\n";
    std::cout << "  Avg latency:   " << r.avg_latency_ns << " ns\n";
    std::cout << "  P50 latency:   " << r.p50_latency_ns << " ns\n";
    std::cout << "  P99 latency:   " << r.p99_latency_ns << " ns\n";
    std::cout << "  Max latency:   " << r.max_latency_ns << " ns\n";
    std::cout << "  Throughput:    " << r.throughput_ops_sec / 1e6 << " Mops/s\n";
    std::cout << "  Lookups:       " << r.num_lookups << "\n\n";
}

void print_csv_header() {
    std::cout << "index,build_time_ms,memory_mb,avg_ns,p50_ns,p99_ns,max_ns,mops_sec,num_lookups\n";
}

void print_csv_row(const BenchmarkResult& r) {
    std::cout << r.index_name << ","
              << r.build_time_ms << ","
              << r.memory_bytes / (1024.0 * 1024.0) << ","
              << r.avg_latency_ns << ","
              << r.p50_latency_ns << ","
              << r.p99_latency_ns << ","
              << r.max_latency_ns << ","
              << r.throughput_ops_sec / 1e6 << ","
              << r.num_lookups << "\n";
}

} // namespace Benchmark
