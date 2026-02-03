#pragma once
#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>
#include <functional>

struct BenchmarkResult {
    std::string index_name;
    double build_time_ms;
    size_t memory_bytes;
    double avg_latency_ns;
    double p50_latency_ns;
    double p99_latency_ns;
    double max_latency_ns;
    double throughput_ops_sec;
    size_t num_lookups;
};

enum class WorkloadType {
    RANDOM_EXISTING,
    RANDOM_NON_EXISTING,
    SEQUENTIAL,
    ZIPFIAN
};

namespace Benchmark {

// Generate lookup keys for a given workload type
std::vector<uint64_t> generate_workload(
    const std::vector<uint64_t>& data,
    WorkloadType type,
    size_t num_keys,
    uint64_t seed = 42
);

// Run a benchmark: calls lookup_fn for each key, collects latency stats.
// warmup_rounds are untimed; timed_rounds are measured; returns median run.
BenchmarkResult run(
    const std::string& index_name,
    const std::vector<uint64_t>& keys,
    std::function<int64_t(uint64_t)> lookup_fn,
    double build_time_ms,
    size_t memory_bytes,
    int warmup_rounds = 1,
    int timed_rounds = 5
);

// Print a single result to stdout
void print_result(const BenchmarkResult& r);

// Print CSV header
void print_csv_header();

// Print a single result as CSV row
void print_csv_row(const BenchmarkResult& r);

} // namespace Benchmark
