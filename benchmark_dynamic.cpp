#include "AlexIndex.h"
#include "BTreeIndex.h"
#include "DATree.h"
#include "DataLoader.h"
#include <algorithm>
#include <chrono>
#include <functional>
#include <iomanip>
#include <iostream>
#include <random>
#include <set>
#include <vector>

using namespace std;
using namespace chrono;

struct BenchmarkResult {
  string name;
  double avg_ns;
  double p50_ns;
  double p99_ns;
  double max_ns;
  double throughput_mops;
  size_t ops_count;
};

BenchmarkResult run_timed_ops(const string &name, const vector<uint64_t> &ops,
                              function<void(uint64_t)> op_func) {
  vector<double> latencies;
  latencies.reserve(ops.size());

  for (uint64_t key : ops) {
    auto start = high_resolution_clock::now();
    op_func(key);
    auto end = high_resolution_clock::now();
    latencies.push_back(duration<double, nano>(end - start).count());
  }

  sort(latencies.begin(), latencies.end());

  double sum = 0;
  for (double l : latencies)
    sum += l;

  BenchmarkResult result;
  result.name = name;
  result.ops_count = ops.size();
  result.avg_ns = sum / latencies.size();
  result.p50_ns = latencies[latencies.size() / 2];
  result.p99_ns = latencies[(size_t)(latencies.size() * 0.99)];
  result.max_ns = latencies.back();
  result.throughput_mops = 1e9 / result.avg_ns / 1e6;

  return result;
}

void print_result(const BenchmarkResult &r) {
  cout << "=== " << r.name << " ===" << endl;
  cout << "  Avg latency:   " << fixed << setprecision(1) << r.avg_ns << " ns"
       << endl;
  cout << "  P50 latency:   " << r.p50_ns << " ns" << endl;
  cout << "  P99 latency:   " << r.p99_ns << " ns" << endl;
  cout << "  Max latency:   " << r.max_ns << " ns" << endl;
  cout << "  Throughput:    " << setprecision(4) << r.throughput_mops
       << " Mops/s" << endl;
  cout << "  Operations:    " << r.ops_count << endl << endl;
}

int main(int argc, char *argv[]) {
  size_t num_ops = 100000;
  size_t initial_size = 1000000;

  for (int i = 1; i < argc; i++) {
    string arg = argv[i];
    if (arg == "--ops" && i + 1 < argc)
      num_ops = stoull(argv[++i]);
    if (arg == "--initial" && i + 1 < argc)
      initial_size = stoull(argv[++i]);
  }

  cout << "=== DA-Tree Dynamic Operations Benchmark ===" << endl;
  cout << "Initial size: " << initial_size << " keys" << endl;
  cout << "Operations:   " << num_ops << " each" << endl << endl;

  // Generate initial sorted data
  mt19937_64 rng(42);
  vector<uint64_t> initial_data;
  initial_data.reserve(initial_size);

  // Generate unique sorted keys
  uint64_t key = 1000;
  for (size_t i = 0; i < initial_size; i++) {
    key += (rng() % 100) + 1; // gaps of 1-100
    initial_data.push_back(key);
  }

  // Generate keys for insertion (new keys not in the tree)
  vector<uint64_t> insert_keys;
  insert_keys.reserve(num_ops);
  for (size_t i = 0; i < num_ops; i++) {
    // Generate keys that fall in gaps
    size_t idx = rng() % (initial_data.size() - 1);
    uint64_t new_key =
        initial_data[idx] +
        (rng() % (initial_data[idx + 1] - initial_data[idx] - 1)) + 1;
    if (new_key > initial_data[idx] && new_key < initial_data[idx + 1]) {
      insert_keys.push_back(new_key);
    } else {
      insert_keys.push_back(key++); // fallback: append at end
    }
  }

  // Generate keys for deletion (existing keys)
  vector<uint64_t> delete_keys;
  delete_keys.reserve(num_ops);
  vector<size_t> indices(initial_data.size());
  for (size_t i = 0; i < initial_data.size(); i++)
    indices[i] = i;
  shuffle(indices.begin(), indices.end(), rng);
  for (size_t i = 0; i < min(num_ops, initial_data.size()); i++) {
    delete_keys.push_back(initial_data[indices[i]]);
  }

  // ==================== B-Tree Benchmark ====================
  cout << "--- B-Tree (TLX) ---" << endl;
  {
    BTreeIndex btree;
    btree.bulk_load(initial_data);
    cout << "Initial size: " << btree.size() << endl;

    // Clone for insert test
    BTreeIndex btree_insert;
    btree_insert.bulk_load(initial_data);

    auto insert_result =
        run_timed_ops("BTree/insert", insert_keys,
                      [&](uint64_t k) { btree_insert.insert(k, k); });
    print_result(insert_result);
    cout << "Size after inserts: " << btree_insert.size() << endl << endl;

    // Clone for delete test
    BTreeIndex btree_delete;
    btree_delete.bulk_load(initial_data);

    auto delete_result =
        run_timed_ops("BTree/delete", delete_keys,
                      [&](uint64_t k) { btree_delete.remove(k); });
    print_result(delete_result);
    cout << "Size after deletes: " << btree_delete.size() << endl << endl;

    // Mixed workload: 50% insert, 50% lookup
    BTreeIndex btree_mixed;
    btree_mixed.bulk_load(initial_data);

    vector<uint64_t> mixed_ops;
    mixed_ops.reserve(num_ops);
    for (size_t i = 0; i < num_ops / 2; i++) {
      mixed_ops.push_back(insert_keys[i]);
      mixed_ops.push_back(initial_data[rng() % initial_data.size()]);
    }

    size_t op_idx = 0;
    auto mixed_result = run_timed_ops("BTree/mixed(50%ins,50%lookup)",
                                      mixed_ops, [&](uint64_t k) {
                                        if (op_idx % 2 == 0)
                                          btree_mixed.insert(k, k);
                                        else
                                          btree_mixed.lookup(k);
                                        op_idx++;
                                      });
    print_result(mixed_result);
  }

  // ==================== DA-Tree Benchmark ====================
  cout << "--- DA-Tree ---" << endl;
  {
    DATree datree;
    datree.bulk_load(initial_data);
    cout << "Initial size: " << datree.size() << endl;

    // Insert test
    DATree datree_insert;
    datree_insert.bulk_load(initial_data);

    auto insert_result =
        run_timed_ops("DATree/insert", insert_keys,
                      [&](uint64_t k) { datree_insert.insert(k, k); });
    print_result(insert_result);
    cout << "Size after inserts: " << datree_insert.size() << endl;

    // Print model stats after inserts
    auto stats = datree_insert.model_stats();
    cout << "Model stats after inserts:" << endl;
    cout << "  Inner nodes w/ model: " << stats.inner_nodes_with_model << "/"
         << stats.inner_nodes_total << endl;
    cout << "  Leaf nodes w/ model:  " << stats.leaf_nodes_with_model << "/"
         << stats.leaf_nodes_total << endl;
    cout << "  Avg max_error: " << stats.avg_inner_max_error << " inner, "
         << stats.avg_leaf_max_error << " leaf" << endl;
    // Phase 6: Enhanced reporting
    cout << "  Lazy stats:    " << stats.lazy_skipped_retrains << " skipped, "
         << stats.eager_retrains << " forced" << endl;
    cout << "  Avg hist error:" << stats.avg_leaf_histogram_error
         << " (buckets)" << endl
         << endl;

    // Delete test
    DATree datree_delete;
    datree_delete.bulk_load(initial_data);

    auto delete_result =
        run_timed_ops("DATree/delete", delete_keys,
                      [&](uint64_t k) { datree_delete.remove(k); });
    print_result(delete_result);
    cout << "Size after deletes: " << datree_delete.size() << endl << endl;

    // Mixed workload
    DATree datree_mixed;
    datree_mixed.bulk_load(initial_data);

    vector<uint64_t> mixed_ops;
    mixed_ops.reserve(num_ops);
    for (size_t i = 0; i < num_ops / 2; i++) {
      mixed_ops.push_back(insert_keys[i]);
      mixed_ops.push_back(initial_data[rng() % initial_data.size()]);
    }

    size_t op_idx = 0;
    auto mixed_result = run_timed_ops("DATree/mixed(50%ins,50%lookup)",
                                      mixed_ops, [&](uint64_t k) {
                                        if (op_idx % 2 == 0)
                                          datree_mixed.insert(k, k);
                                        else
                                          datree_mixed.lookup(k);
                                        op_idx++;
                                      });
    print_result(mixed_result);
    print_result(mixed_result);
  }

  // ==================== ALEX Benchmark ====================
  cout << "--- ALEX ---" << endl;
  {
    AlexIndex alex;
    alex.bulk_load(initial_data);
    cout << "Initial size: " << alex.size() << endl;

    // Insert test
    AlexIndex alex_insert;
    alex_insert.bulk_load(initial_data);

    auto insert_result =
        run_timed_ops("ALEX/insert", insert_keys,
                      [&](uint64_t k) { alex_insert.insert(k, k); });
    print_result(insert_result);
    cout << "Size after inserts: " << alex_insert.size() << endl << endl;

    // Delete test
    AlexIndex alex_delete;
    alex_delete.bulk_load(initial_data);

    auto delete_result = run_timed_ops(
        "ALEX/delete", delete_keys, [&](uint64_t k) { alex_delete.remove(k); });
    print_result(delete_result);
    cout << "Size after deletes: " << alex_delete.size() << endl << endl;

    // Mixed workload
    AlexIndex alex_mixed;
    alex_mixed.bulk_load(initial_data);

    vector<uint64_t> mixed_ops;
    mixed_ops.reserve(num_ops);
    for (size_t i = 0; i < num_ops / 2; i++) {
      mixed_ops.push_back(insert_keys[i]);
      mixed_ops.push_back(initial_data[rng() % initial_data.size()]);
    }

    size_t op_idx = 0;
    auto mixed_result = run_timed_ops("ALEX/mixed(50%ins,50%lookup)", mixed_ops,
                                      [&](uint64_t k) {
                                        if (op_idx % 2 == 0)
                                          alex_mixed.insert(k, k);
                                        else
                                          alex_mixed.lookup(k);
                                        op_idx++;
                                      });
    print_result(mixed_result);
  }

  // ==================== Correctness Verification ====================
  cout << "\n=== Correctness Verification ===" << endl;
  {
    DATree datree;
    BTreeIndex btree;

    // Start empty, insert same keys
    vector<uint64_t> test_keys = {100, 50, 150, 25, 75, 125, 175, 10, 30};

    for (uint64_t k : test_keys) {
      datree.insert(k, k * 10);
      btree.insert(k, k * 10);
    }

    cout << "After inserting " << test_keys.size() << " keys:" << endl;
    cout << "  DATree size: " << datree.size() << endl;
    cout << "  BTree size:  " << btree.size() << endl;

    // Verify all lookups match
    bool all_match = true;
    for (uint64_t k : test_keys) {
      int64_t da_val = datree.lookup(k);
      int64_t bt_val = btree.lookup(k);
      if (da_val != bt_val) {
        cout << "  MISMATCH: key=" << k << " DATree=" << da_val
             << " BTree=" << bt_val << endl;
        all_match = false;
      }
    }
    if (all_match)
      cout << "  All lookups match!" << endl;

    // Delete some keys
    vector<uint64_t> del_keys = {50, 125, 10};
    for (uint64_t k : del_keys) {
      datree.remove(k);
      btree.remove(k);
    }

    cout << "After deleting " << del_keys.size() << " keys:" << endl;
    cout << "  DATree size: " << datree.size() << endl;
    cout << "  BTree size:  " << btree.size() << endl;

    // Verify deleted keys are gone
    bool deletes_ok = true;
    for (uint64_t k : del_keys) {
      if (datree.lookup(k) != -1) {
        cout << "  ERROR: key " << k << " still found in DATree" << endl;
        deletes_ok = false;
      }
      if (btree.lookup(k) != -1) {
        cout << "  ERROR: key " << k << " still found in BTree" << endl;
        deletes_ok = false;
      }
    }
    if (deletes_ok)
      cout << "  Deleted keys correctly removed!" << endl;

    // Verify remaining keys still work
    bool remaining_ok = true;
    for (uint64_t k : test_keys) {
      bool was_deleted =
          find(del_keys.begin(), del_keys.end(), k) != del_keys.end();
      if (!was_deleted) {
        int64_t da_val = datree.lookup(k);
        int64_t bt_val = btree.lookup(k);
        if (da_val != bt_val || da_val != (int64_t)(k * 10)) {
          cout << "  ERROR: key " << k << " has wrong value" << endl;
          remaining_ok = false;
        }
      }
    }
    if (remaining_ok)
      cout << "  Remaining keys correct!" << endl;
  }

  // ==================== Stress Test ====================
  cout << "\n=== Stress Test (random insert/delete) ===" << endl;
  {
    DATree datree;
    BTreeIndex btree;
    mt19937_64 rng2(123);

    size_t stress_ops = 10000;
    size_t insert_count = 0, delete_count = 0;
    set<uint64_t> present_keys;

    for (size_t i = 0; i < stress_ops; i++) {
      if (present_keys.empty() || (rng2() % 100) < 60) {
        // 60% insert
        uint64_t k = rng2() % 1000000;
        datree.insert(k, k);
        btree.insert(k, k);
        present_keys.insert(k);
        insert_count++;
      } else {
        // 40% delete
        auto it = present_keys.begin();
        advance(it, rng2() % present_keys.size());
        uint64_t k = *it;
        datree.remove(k);
        btree.remove(k);
        present_keys.erase(it);
        delete_count++;
      }
    }

    cout << "Performed " << insert_count << " inserts, " << delete_count
         << " deletes" << endl;
    cout << "Final sizes: DATree=" << datree.size() << " BTree=" << btree.size()
         << " Expected=" << present_keys.size() << endl;

    // Verify final state
    bool final_ok = true;
    for (uint64_t k : present_keys) {
      if (datree.lookup(k) != (int64_t)k) {
        final_ok = false;
        break;
      }
    }
    cout << "Final state verification: " << (final_ok ? "PASSED" : "FAILED")
         << endl;
  }

  return 0;
}
