// LinearAllocatorTest.hpp
//
// TEST-001: tests are now self-registering (see src/Engine/Tests/
// TestFramework.hpp) and run through the EngineTests runner via CTest.
// The old global `void TestLinearAllocator();` declaration was removed:
// tests are no longer embedded in the runtime library or Application.
// Suite name: "memory".
#pragma once
