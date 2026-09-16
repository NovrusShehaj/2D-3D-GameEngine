// StressTest.hpp
//
// TEST-001/PERF-001: tests are self-registering and run through the
// EngineTests runner via CTest; see LinearAllocatorTest.hpp for the
// migration note. Stress coverage here is bounded correctness stress
// (reuse/exhaustion invariants); timing moved to benchmarks/FoundationBench.
// Suite name: "memory".
#pragma once
