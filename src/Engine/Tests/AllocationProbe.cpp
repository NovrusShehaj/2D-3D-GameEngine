#include "AllocationProbe.hpp"
#include <cstdlib>
#include <new>
namespace Probe { int failAfter=-1; std::size_t allocations=0; }
void* operator new(std::size_t size) {
    if(Probe::failAfter==0) { Probe::failAfter=-1;throw std::bad_alloc(); }
    if(Probe::failAfter>0) --Probe::failAfter;
    void* p=std::malloc(size?size:1);if(!p) throw std::bad_alloc();++Probe::allocations;return p;
}
void* operator new[](std::size_t n) { return ::operator new(n); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p,std::size_t) noexcept { std::free(p); }
void operator delete[](void* p,std::size_t) noexcept { std::free(p); }
