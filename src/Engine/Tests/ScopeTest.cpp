#include "Engine/Memory/Memory.hpp"
#include <iostream>

void TestScope() {
    Engine::Scope<int> scopePtr = Engine::CreateScope<int>(42);

    if (*scopePtr != 42) {
        std::cerr << "Scope test failed!" << std::endl;
        return;
    }

    std::cout << "Scope test passed!" << std::endl;
}
