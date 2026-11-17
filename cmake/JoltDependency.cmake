# P16: larger dependencies use a full-commit archive plus a content hash.
include(FetchContent)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
set(OVERRIDE_CXX_FLAGS OFF CACHE BOOL "" FORCE)
set(INTERPROCEDURAL_OPTIMIZATION OFF CACHE BOOL "" FORCE)
set(CROSS_PLATFORM_DETERMINISTIC ON CACHE BOOL "" FORCE)
set(CPP_RTTI_ENABLED ON CACHE BOOL "" FORCE)
set(ENABLE_ALL_WARNINGS OFF CACHE BOOL "" FORCE)
set(ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(USE_STATIC_MSVC_RUNTIME_LIBRARY OFF CACHE BOOL "" FORCE)
set(DEBUG_RENDERER_IN_DISTRIBUTION ON CACHE BOOL "" FORCE)
set(PROFILER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
set(JPH_USE_DX12 OFF CACHE BOOL "" FORCE)
set(JPH_USE_VK OFF CACHE BOOL "" FORCE)
set(JPH_USE_MTL OFF CACHE BOOL "" FORCE)
set(JPH_USE_CPU_COMPUTE OFF CACHE BOOL "" FORCE)
foreach(feature IN ITEMS SSE4_1 SSE4_2 AVX AVX2 AVX512 LZCNT TZCNT F16C FMADD)
    set(USE_${feature} OFF CACHE BOOL "" FORCE)
endforeach()
FetchContent_Declare(jolt
    URL https://codeload.github.com/jrouwe/JoltPhysics/tar.gz/e77f175595e64cb44218cc9d9d56fc365ad0e36a
    URL_HASH SHA256=1f32328fb763135de10a244568d6ccb2ed9b1e6593fafe6dc6db5b2719d330bd
    SOURCE_SUBDIR Build)
FetchContent_MakeAvailable(jolt)
if(ENGINE_ENABLE_SANITIZERS)
    target_compile_options(Jolt PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(Jolt PUBLIC -fsanitize=address,undefined)
endif()
if(ENGINE_ENABLE_TSAN)
    target_compile_options(Jolt PRIVATE -fsanitize=thread -fno-omit-frame-pointer)
    target_link_options(Jolt PUBLIC -fsanitize=thread)
endif()

# P20: verified backport of upstream 5.7 job-completion synchronization, without
# changing the 5.6 solver or the user's FetchContent source tree.
file(SHA256 "${jolt_SOURCE_DIR}/Jolt/Core/JobSystem.h" jolt_original_job_hash)
if(NOT jolt_original_job_hash STREQUAL "d884df960c24ec0fff2f531c7b15883d9535f91189697c3165fdf71c912dc57a")
    message(FATAL_ERROR "Jolt JobSystem.h differs from the reviewed 5.6 source pin")
endif()
set(ENGINE_JOLT_COMPAT_INCLUDE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/jolt/compat")
target_include_directories(Jolt BEFORE PUBLIC
    $<BUILD_INTERFACE:${ENGINE_JOLT_COMPAT_INCLUDE}>)
