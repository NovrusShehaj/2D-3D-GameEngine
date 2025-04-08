#include "Engine/Memory/Memory.hpp"
#include <iostream>

void TestRef() {
    Engine::Ref<int> refPtr = Engine::CreateRef<int>(100);

    if (*refPtr != 100) {
        std::cerr << "Ref test failed!" << std::endl;
        return;
    }

    std::cout << "Ref test passed!" << std::endl;
}
