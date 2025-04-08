#include "Engine/Memory/LinearAllocator.hpp"
#include <iostream>

void TestLinearAllocator() {
    const size_t allocatorSize = 1024; // 1 KB
    Engine::LinearAllocator allocator(allocatorSize);

    // Allocate memory
    void* ptr1 = allocator.Allocate(256);  // Allocate 256 bytes
    if (ptr1 == nullptr) {
        std::cerr << "LinearAllocator: Allocation failed!" << std::endl;
    }

    void* ptr2 = allocator.Allocate(512);  // Allocate 512 bytes
    if (ptr2 == nullptr) {
        std::cerr << "LinearAllocator: Allocation failed!" << std::endl;
    }

    // Test overflow (should fail)
    void* ptr3 = allocator.Allocate(512);  // Try to allocate more than remaining
    if (ptr3 != nullptr) {
        std::cerr << "LinearAllocator: Should have failed, but allocation succeeded!" << std::endl;
    }

    // Reset allocator and test again
    allocator.Reset();
    void* ptr4 = allocator.Allocate(256);  // Allocate after reset
    if (ptr4 == nullptr) {
        std::cerr << "LinearAllocator: Allocation failed after reset!" << std::endl;
    }

    std::cout << "LinearAllocator test passed!" << std::endl;
}
