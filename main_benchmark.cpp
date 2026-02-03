#include "AlexIndex.h"
#include "BTreeIndex.h"
#include "Benchmark.h"
#include "BinarySearch.h"
#include "DATree.h"
#include "DataLoader.h"
#include "PGMIndex.h"
#include <chrono>
#include <iostream>
#include <string>
#include <vector>

using namespace std;

int main(int argc, char *argv[]) {
  string data_path = "data/wiki_ts_200M_uint64";
  size_t num_lookups = 1000000;
  bool csv_mode = false;

  // Simple arg parsing
  for (int i = 1; i < argc; i++) {
    string arg = argv[i];
    if (arg == "--csv")
      csv_mode = true;
    else if (arg == "--data" && i + 1 < argc)
      data_path = argv[++i];
    else if (arg == "--lookups" && i + 1 < argc)
      num_lookups = stoull(argv[++i]);
  }

  cout << "Loading data from " << data_path << "...\n";
  auto data = DataLoader::load_data(data_path);
  cout << "Loaded " << data.size() << " elements.\n\n";

  // --- Build indexes ---
  // Binary Search: no build needed
  double bs_build_ms = 0.0;
  size_t bs_memory = data.size() * sizeof(uint64_t); // just the sorted array

  // B-Tree
  BTreeIndex btree;
  auto t0 = chrono::high_resolution_clock::now();
  btree.bulk_load(data);
  auto t1 = chrono::high_resolution_clock::now();
  double bt_build_ms = chrono::duration<double, milli>(t1 - t0).count();
  // Approximate memory: TLX doesn't expose this easily, estimate from data size
  size_t bt_memory =
      data.size() * (sizeof(uint64_t) * 2 + 16); // rough estimate

  // DA-Tree
  DATree datree;
  t0 = chrono::high_resolution_clock::now();
  datree.bulk_load(data);
  t1 = chrono::high_resolution_clock::now();
  double da_build_ms = chrono::duration<double, milli>(t1 - t0).count();
  size_t da_memory = datree.memory_usage();

  // PGM-Index
  PGMIndexWrapper pgm;
  t0 = chrono::high_resolution_clock::now();
  pgm.bulk_load(data);
  t1 = chrono::high_resolution_clock::now();
  double pgm_build_ms = chrono::duration<double, milli>(t1 - t0).count();
  size_t pgm_memory = pgm.size_in_bytes() +
                      data.size() * sizeof(uint64_t); // index + data array

  // ALEX
  AlexIndex alex;
  t0 = chrono::high_resolution_clock::now();
  alex.bulk_load(data);
  t1 = chrono::high_resolution_clock::now();
  double alex_build_ms = chrono::duration<double, milli>(t1 - t0).count();
  size_t alex_memory = alex.memory_usage();

  cout << "\n--- Index Statistics ---\n";
  cout << "PGM-Index: " << pgm.segments_count() << " segments, " << pgm.height()
       << " levels\n";
  cout << "PGM-Index size: " << pgm.size_in_bytes() / 1024.0 << " KB\n\n";

  // --- Workloads ---
  struct WorkloadDef {
    string name;
    WorkloadType type;
  };
  vector<WorkloadDef> workloads = {
      {"random_existing", WorkloadType::RANDOM_EXISTING},
      {"random_non_existing", WorkloadType::RANDOM_NON_EXISTING},
      {"sequential", WorkloadType::SEQUENTIAL},
      {"zipfian", WorkloadType::ZIPFIAN}};

  if (csv_mode) {
    Benchmark::print_csv_header();
  }

  for (auto &wl : workloads) {
    cout << "--- Workload: " << wl.name << " (" << num_lookups
         << " lookups) ---\n";
    auto keys = Benchmark::generate_workload(data, wl.type, num_lookups);

    // Binary Search
    auto bs_result = Benchmark::run(
        "BinarySearch/" + wl.name, keys,
        [&](uint64_t key) { return Indexing::binary_search_lookup(data, key); },
        bs_build_ms, bs_memory);

    // B-Tree
    auto bt_result = Benchmark::run(
        "BTree/" + wl.name, keys,
        [&](uint64_t key) { return btree.lookup(key); }, bt_build_ms,
        bt_memory);

    // DA-Tree
    auto da_result = Benchmark::run(
        "DATree/" + wl.name, keys,
        [&](uint64_t key) { return datree.lookup(key); }, da_build_ms,
        da_memory);

    // PGM-Index
    auto pgm_result = Benchmark::run(
        "PGM-Index/" + wl.name, keys,
        [&](uint64_t key) { return pgm.lookup(key); }, pgm_build_ms,
        pgm_memory);

    // ALEX
    auto alex_result = Benchmark::run(
        "ALEX/" + wl.name, keys, [&](uint64_t key) { return alex.lookup(key); },
        alex_build_ms, alex_memory);

    if (csv_mode) {
      Benchmark::print_csv_row(bs_result);
      Benchmark::print_csv_row(bt_result);
      Benchmark::print_csv_row(da_result);
      Benchmark::print_csv_row(pgm_result);
      Benchmark::print_csv_row(alex_result);
    } else {
      Benchmark::print_result(bs_result);
      Benchmark::print_result(bt_result);
      Benchmark::print_result(da_result);
      Benchmark::print_result(pgm_result);
      Benchmark::print_result(alex_result);
    }
  }

  // Print DA-Tree model stats
  cout << "\n--- DA-Tree Model Statistics ---\n";
  auto stats = datree.model_stats();
  cout << "  Inner nodes total:    " << stats.inner_nodes_total << "\n";
  cout << "  Inner nodes w/ model: " << stats.inner_nodes_with_model << "\n";
  cout << "  Leaf nodes total:     " << stats.leaf_nodes_total << "\n";
  cout << "  Leaf nodes w/ model:  " << stats.leaf_nodes_with_model << "\n";
  cout << "  Avg inner max_error:  " << stats.avg_inner_max_error << "\n";
  cout << "  Avg leaf max_error:   " << stats.avg_leaf_max_error << "\n";

  // --- Milestone 5: Fan-out sweep ---
  cout << "\n========== FAN-OUT SWEEP ==========\n";
  int fanouts[] = {16, 32, 64, 128, 256};
  auto sweep_keys = Benchmark::generate_workload(
      data, WorkloadType::RANDOM_EXISTING, num_lookups);

  if (csv_mode) {
    cout << "\nfanout,index,build_time_ms,memory_mb,avg_ns,p50_ns,p99_ns,max_"
            "ns,mops_sec\n";
  }

  for (int fo : fanouts) {
    cout << "\n--- Fan-out: " << fo << " ---\n";

    // DA-Tree with this fan-out
    DATree da_fo(fo, fo);
    t0 = chrono::high_resolution_clock::now();
    da_fo.bulk_load(data);
    t1 = chrono::high_resolution_clock::now();
    double fo_build_ms = chrono::duration<double, milli>(t1 - t0).count();
    size_t fo_memory = da_fo.memory_usage();

    auto fo_result = Benchmark::run(
        "DATree-" + to_string(fo), sweep_keys,
        [&](uint64_t key) { return da_fo.lookup(key); }, fo_build_ms,
        fo_memory);

    auto fo_stats = da_fo.model_stats();

    if (csv_mode) {
      cout << fo << ",";
      Benchmark::print_csv_row(fo_result);
    } else {
      Benchmark::print_result(fo_result);
      cout << "  Nodes w/ model: " << fo_stats.inner_nodes_with_model << "/"
           << fo_stats.inner_nodes_total << " inner, "
           << fo_stats.leaf_nodes_with_model << "/" << fo_stats.leaf_nodes_total
           << " leaf\n";
      cout << "  Avg max_error: " << fo_stats.avg_inner_max_error << " inner, "
           << fo_stats.avg_leaf_max_error << " leaf\n";
    }
  }

  return 0;
}
