#include "DataLoader.h"
#include <fstream>
#include <iostream>

std::vector<uint64_t> DataLoader::load_data(const std::string& filename) {
    std::ifstream in(filename, std::ios::binary);
    if(!in) throw std::runtime_error("Error opening file " + filename);

    uint64_t num_elements;
    in.read(reinterpret_cast<char*>(&num_elements), sizeof(uint64_t));

    std::vector<uint64_t> data(num_elements);
    // Read the entire block into the pre-allocated vector
    in.read(reinterpret_cast<char*>(data.data()), num_elements * sizeof(uint64_t));
    
    return data;
}