#include <iostream>
#include <chrono>
#include "DataLoader.h"
#include "BinarySearch.h"
#include "BTreeIndex.h"
#include "DATree.h"

using namespace std;

int main() {

    auto data = DataLoader::load_data("data/wiki_ts_200M_uint64");

    //loading data into B tree
    BTreeIndex btree;
    btree.bulk_load(data);

    //loading data into DA-Tree
    DATree datree;
    datree.bulk_load(data);

    uint64_t key = data[500]; //output should be 500

    //Benchmark Binary Search
    auto start = chrono::high_resolution_clock::now();
    int64_t idx1 = Indexing::binary_search_lookup(data, key);
    auto end = chrono::high_resolution_clock::now();

    cout<<"Binary Search Index: "<< idx1 << "\tTime: " << chrono::duration<double, nano> (end-start).count() << "ns\n";

    //Benchmark B-Tree
    start = chrono::high_resolution_clock::now();
    int64_t idx2 = btree.lookup(key);
    end = chrono::high_resolution_clock::now();

    cout<<"B-tree Index: "<< idx2 << "\tTime: " << chrono::duration<double, nano> (end-start).count() << "ns\n";

    //Benchmark DA-Tree
    start = chrono::high_resolution_clock::now();
    int64_t idx3 = datree.lookup(key);
    end = chrono::high_resolution_clock::now();

    cout<<"DA-tree Index: "<< idx3 << "\tTime: " << chrono::duration<double, nano> (end-start).count() << "ns\n";

    return 0;
}