// ScopeTest.hpp
//
// TEST-001: tests are self-registering and run through the EngineTests
// runner via CTest; see LinearAllocatorTest.hpp for the migration note.
// The nonexistent Engine::Scope<T>/CreateScope<T> wrappers are replaced by
// real allocator ownership/lifetime regressions (also absorbs the deleted
// RefTest coverage; no Ref implementation exists to test).
// Suite name: "memory".
#pragma once
