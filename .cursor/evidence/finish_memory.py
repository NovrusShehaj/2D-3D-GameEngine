from pathlib import Path
p=Path('include/Engine/Memory/Allocator.hpp');s=p.read_text().replace('#include <cstddef>','#include <cstddef>\n#include <limits>').replace('0xFFFFFFFFFFFFFFFFull','std::numeric_limits<std::size_t>::max()');p.write_text(s)
p=Path('src/Engine/Memory/LinearAllocator.cpp');s=p.read_text().replace('#include <cstdlib>','#include <cstdlib>\n#include <cstdint>');a=s.index('        bool overflow = false;');b=s.index('        void* ptr',a);s=s[:a]+'''        const auto address = reinterpret_cast<std::uintptr_t>(m_Start + m_Offset);
        const std::size_t padding = (alignment - (address & (alignment - 1))) & (alignment - 1);
        const std::size_t remaining = m_Size - m_Offset;
        if (padding > remaining || size > remaining - padding) return nullptr;
        const std::size_t alignedOffset = m_Offset + padding;

'''+s[b:];p.write_text(s)
p=Path('include/Engine/Memory/PoolAllocator.hpp');s=p.read_text();a=s.index('//  * Allocate(size');b=s.index('//  * Deallocate',a);s=s[:a]+'''//  * Allocate rejects zero/oversized size and incompatible alignment without
//    consuming a slot. Allocate() requests the configured object size/alignment.
'''+s[b:];a=s.index('        // Slot-style');b=s.index('        void Deallocate',a);s=s[:a]+'''        void* Allocate() { return Allocate(m_ObjectSize, m_Alignment); }
        void* Allocate(std::size_t size,
                       std::size_t alignment = alignof(std::max_align_t)) override;
'''+s[b:];s=s.replace('#include <cstddef>','#include <cstddef>\n#include <vector>').replace('O(1) words','one byte per slot').replace('        unsigned char* m_Start','        std::vector<unsigned char> m_Occupied;\n        std::size_t m_ObjectSize = 0;\n        std::size_t m_Alignment = 0;\n        unsigned char* m_Start');p.write_text(s)
p=Path('src/Engine/Memory/PoolAllocator.cpp');s=p.read_text().replace('if (!MemoryDetail::IsPowerOfTwo(objectAlignment)', 'if (objectSize == 0 || !MemoryDetail::IsPowerOfTwo(objectAlignment)').replace('MemoryDetail::AlignUp(base, objectAlignment, overflow)','MemoryDetail::AlignUp(base, objectAlignment < alignof(void*) ? alignof(void*) : objectAlignment, overflow)').replace('        m_Stride = stride;','        m_ObjectSize = objectSize;\n        m_Alignment = objectAlignment;\n        m_Stride = stride;').replace('        m_Start = static_cast','        m_Occupied.resize(m_SlotCount, 0);\n        m_Start = static_cast');s=s.replace('void* PoolAllocator::Allocate(std::size_t, std::size_t) {','void* PoolAllocator::Allocate(std::size_t size, std::size_t alignment) {\n        if (size == 0 || size > m_ObjectSize || !MemoryDetail::IsPowerOfTwo(alignment) ||\n            alignment > m_Alignment) return nullptr;');s=s.replace('        ++m_Outstanding;','        m_Occupied[static_cast<std::size_t>(static_cast<unsigned char*>(slot) - m_Start) / m_Stride] = 1;\n        ++m_Outstanding;');a=s.index('        // Double-free detection');b=s.index('        *reinterpret_cast',a);s=s[:a]+'''        if (!m_Occupied[index]) return;
        m_Occupied[index] = 0;

'''+s[b:];s=s.replace('        m_FreeList = reinterpret_cast<void**>(m_Start);','        std::fill(m_Occupied.begin(), m_Occupied.end(), 0);\n        m_FreeList = reinterpret_cast<void**>(m_Start);').replace('#include <cstdint>','#include <cstdint>\n#include <algorithm>');p.write_text(s)
p=Path('include/Engine/Memory/Memory.hpp');s=p.read_text().replace('#include "LinearAllocator.hpp"','#include "LinearAllocator.hpp"\n#include <memory>').replace('static LinearAllocator* s_LinearAllocator','static std::unique_ptr<LinearAllocator> s_LinearAllocator').replace('static PoolAllocator* s_PoolAllocator','static std::unique_ptr<PoolAllocator> s_PoolAllocator').replace('// Returns true on success (including the already-initialized case\n        // being rejected without side effects). Never leaves partial state.','// Returns true on success; repeated Init returns false. Allocation failure\n        // throws with no published partial state.');p.write_text(s)
p=Path('src/Engine/Memory/Memory.cpp');s=p.read_text().replace('LinearAllocator* Memory::s_LinearAllocator = nullptr','std::unique_ptr<LinearAllocator> Memory::s_LinearAllocator').replace('PoolAllocator* Memory::s_PoolAllocator = nullptr','std::unique_ptr<PoolAllocator> Memory::s_PoolAllocator');a=s.index('        return InitForTesting');b=s.index('\n    }',a);s=s[:a]+'''        auto linear = std::make_unique<LinearAllocator>(1024 * 1024);
        auto pool = std::make_unique<PoolAllocator>(64, alignof(std::max_align_t), 1024 * 64);
        s_LinearAllocator = std::move(linear);
        s_PoolAllocator = std::move(pool);
        s_Initialized = true;
        return true;'''+s[b:];s=s.replace('s_LinearAllocator = linear','s_LinearAllocator.reset(linear)').replace('s_PoolAllocator = pool','s_PoolAllocator.reset(pool)').replace('delete s_LinearAllocator;','s_LinearAllocator.reset();').replace('delete s_PoolAllocator;','s_PoolAllocator.reset();').replace('return s_LinearAllocator;','return s_LinearAllocator.get();').replace('return s_PoolAllocator;','return s_PoolAllocator.get();');p.write_text(s)
p=Path('src/Engine/Tests/PoolAllocatorTest.cpp');s=p.read_text();a=s.index('    CHECK(pool.Allocate(1000000');b=s.index('\n}',a);s=s[:a]+'''    CHECK(pool.Allocate(1000000, 4096) == nullptr);
    CHECK(pool.Allocate(0, 1) == nullptr);
    CHECK(pool.Allocate(1, 0) == nullptr);
    CHECK(pool.Allocate(1, 3) == nullptr);
    CHECK(pool.GetOutstandingCount() == 0);
    CHECK(pool.GetUsed() == 0);'''+s[b:];p.write_text(s)
