#include "Engine/Memory/LinearAllocator.hpp"
#include "Engine/Memory/PoolAllocator.hpp"
#include <iostream>
#include <vector>

void StressTestAllocators() {
    const size_t allocatorSize = 1024 * 1024;  // 1 MB
    Engine::LinearAllocator linearAllocator(allocatorSize);
    Engine::PoolAllocator poolAllocator(allocatorSize, 64); // Pool size of 1 MB with 64-byte objects

    std::vector<void*> linearAllocations;
    std::vector<void*> poolAllocations;

    // Stress test LinearAllocator with 1000 allocations
    for (size_t i = 0; i < 1000; ++i) {
        void* ptr = linearAllocator.Allocate(64);
        if (ptr == nullptr) {
            std::cerr << "LinearAllocator: Allocation failed!" << std::endl;
            return;
        }
        linearAllocations.push_back(ptr);
    }

    // Stress test PoolAllocator with 1000 allocations
    for (size_t i = 0; i < 1000; ++i) {
        void* ptr = poolAllocator.Allocate(64, alignof(std::max_align_t));
        if (ptr == nullptr) {
            std::cerr << "PoolAllocator: Allocation failed!" << std::endl;
            return;
        }
        poolAllocations.push_back(ptr);
    }

    // Cleanup
    for (auto ptr : linearAllocations) {
        linearAllocator.Deallocate(ptr);
    }

    for (auto ptr : poolAllocations) {
        poolAllocator.Deallocate(ptr);
    }

    std::cout << "Stress test passed!" << std::endl;
}
