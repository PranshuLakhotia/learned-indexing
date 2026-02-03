CXX = g++
CXXFLAGS = -O3 -std=c++17 -Ithird_party -Iinclude

COMMON_SRC = src/DATree.cpp src/BTreeIndex.cpp src/BinarySearch.cpp src/DataLoader.cpp

benchmark: main_benchmark.cpp $(COMMON_SRC) src/Benchmark.cpp
	$(CXX) $(CXXFLAGS) $^ -o benchmark.exe

dynamic: benchmark_dynamic.cpp $(COMMON_SRC)
	$(CXX) $(CXXFLAGS) $^ -o dynamic_benchmark.exe

quick: main.cpp $(COMMON_SRC)
	$(CXX) $(CXXFLAGS) $^ -o quick_test.exe

clean:
	rm -f benchmark.exe quick_test.exe

.PHONY: clean
