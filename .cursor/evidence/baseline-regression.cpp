#include <Engine/Memory/Memory.hpp>
#include <cstdint>
#include <iostream>
#include <type_traits>
int main() {
 int failures=0;
 {Engine::LinearAllocator a(64);a.Allocate(1,1);if(a.Allocate(SIZE_MAX,1)!=nullptr) {std::cout<<"linear overflow accepted\n";++failures;}}
 {Engine::PoolAllocator a(64,16,128);if(a.Allocate(65,16)!=nullptr) {std::cout<<"pool oversized request accepted\n";++failures;}}
 if(std::is_copy_constructible<Engine::PoolAllocator>::value) {std::cout<<"pool shallow copy allowed\n";++failures;}
 Engine::Memory::Init();Engine::Memory::Shutdown();if(Engine::Memory::GetLinearAllocator()!=nullptr || Engine::Memory::GetPoolAllocator()!=nullptr) {std::cout<<"service publishes dangling pointers\n";++failures;}
 return failures?1:0;
}
