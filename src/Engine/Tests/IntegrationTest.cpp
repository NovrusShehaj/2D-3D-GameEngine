#include "Engine/Memory/LinearAllocator.hpp"
#include "Engine/Memory/PoolAllocator.hpp"
#include <iostream>

void TestMemoryManagement() {
    Engine::LinearAllocator linearAllocator(1024 * 1024);  // 1MB linear allocator
    Engine::PoolAllocator poolAllocator(1024 * 1024, 64); // 1MB pool allocator with 64-byte objects

    // Simulate a scenario where both allocators are used
    void* object1 = linearAllocator.Allocate(256);  // Allocate from linear
    void* object2 = poolAllocator.Allocate(64, alignof(std::max_align_t));  // Allocate from pool

    if (object1 == nullptr || object2 == nullptr) {
        std::cerr << "Memory management test failed!" << std::endl;
        return;
    }

    // Simulate deallocation
    linearAllocator.Deallocate(object1);
    poolAllocator.Deallocate(object2);

    std::cout << "Memory management integration test passed!" << std::endl;
}
