#pragma once
#include <vector>
#include <cstdint>
#include <string>

namespace DataLoader {
    //Stnadard fast binary read
    std::vector<uint64_t> load_data(const std::string& filename);
}