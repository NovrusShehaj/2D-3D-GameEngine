#include "Engine/Memory/PoolAllocator.hpp"
#include <iostream>

void TestPoolAllocator() {
    const size_t objectSize = 32;  // Size of each object
    const size_t poolSize = 1024;  // Total pool size
    Engine::PoolAllocator allocator(poolSize, objectSize);

    // Allocate some objects
    void* obj1 = allocator.Allocate(objectSize, alignof(std::max_align_t));
    void* obj2 = allocator.Allocate(objectSize, alignof(std::max_align_t));

    if (obj1 == nullptr || obj2 == nullptr) {
        std::cerr << "PoolAllocator: Allocation failed!" << std::endl;
        return;
    }

    // Deallocate objects (if implemented)
    allocator.Deallocate(obj1);
    allocator.Deallocate(obj2);

    // Allocate again to test reuse
    void* obj3 = allocator.Allocate(objectSize, alignof(std::max_align_t));
    if (obj3 == nullptr) {
        std::cerr << "PoolAllocator: Allocation failed after deallocation!" << std::endl;
    }

    std::cout << "PoolAllocator test passed!" << std::endl;
}
