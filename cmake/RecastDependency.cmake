# P23: Recast/Detour/DetourCrowd navigation (zlib licence), unmodified v1.6.0
# full-commit archive verified by SHA256, compiled privately into the Engine
# library. Public engine headers expose no Recast/Detour types.
# Offline: -DFETCHCONTENT_SOURCE_DIR_RECASTNAVIGATION=/path/to/recast-source.
include(FetchContent)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
FetchContent_Declare(recastnavigation
    URL https://codeload.github.com/recastnavigation/recastnavigation/tar.gz/6dc1667f580357e8a2154c28b7867bea7e8ad3a7
    URL_HASH SHA256=f565cc91b85df95a656cfc672e41c02e8aa44ba2363905aa8277ce20ea87491d
    # Populate only: upstream's own CMake project (demo/tests/install) is not used.
    SOURCE_SUBDIR engine-populate-only)
FetchContent_MakeAvailable(recastnavigation)
set(recast_dir "${recastnavigation_SOURCE_DIR}")
if(NOT EXISTS "${recast_dir}/Detour/Include/DetourNavMesh.h")
    message(FATAL_ERROR "Recast/Detour source not found in ${recast_dir}")
endif()
file(SHA256 "${recast_dir}/Detour/Include/DetourNavMesh.h" recast_navmesh_hash)
if(NOT recast_navmesh_hash STREQUAL "09e9bf590eea65048eb4646f5561023e2894d53cb774a869f175d17e96a735cb")
    message(FATAL_ERROR "Detour headers differ from the reviewed v1.6.0 source pin")
endif()
set(recast_units
    Recast/Source/Recast Recast/Source/RecastAlloc Recast/Source/RecastArea
    Recast/Source/RecastAssert Recast/Source/RecastContour Recast/Source/RecastFilter
    Recast/Source/RecastLayers Recast/Source/RecastMesh Recast/Source/RecastMeshDetail
    Recast/Source/RecastRasterization Recast/Source/RecastRegion
    Detour/Source/DetourAlloc Detour/Source/DetourAssert Detour/Source/DetourCommon
    Detour/Source/DetourNavMesh Detour/Source/DetourNavMeshBuilder
    Detour/Source/DetourNavMeshQuery Detour/Source/DetourNode
    DetourCrowd/Source/DetourCrowd DetourCrowd/Source/DetourLocalBoundary
    DetourCrowd/Source/DetourObstacleAvoidance DetourCrowd/Source/DetourPathCorridor
    DetourCrowd/Source/DetourPathQueue)
set(recast_sources "")
foreach(unit IN LISTS recast_units)
    list(APPEND recast_sources "${recast_dir}/${unit}.cpp")
endforeach()
# P23 local modification: DetourProximityGrid.cpp's spatial hash overflows signed
# int (undefined behaviour). Compile the marked compat copy instead, but only if
# the upstream file is exactly the reviewed v1.6.0 source it was derived from.
file(SHA256 "${recast_dir}/DetourCrowd/Source/DetourProximityGrid.cpp" recast_grid_hash)
if(NOT recast_grid_hash STREQUAL "ba4acb2161cfca60ec10669eafc665230150b6856efa33c0afa0c39f321a2521")
    message(FATAL_ERROR "DetourProximityGrid.cpp differs from the reviewed v1.6.0 source")
endif()
list(APPEND recast_sources
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/recastnavigation/compat/DetourProximityGrid.cpp")
add_library(recast_nav OBJECT ${recast_sources})
set(ENGINE_RECAST_INCLUDE
    "${recast_dir}/Recast/Include" "${recast_dir}/Detour/Include"
    "${recast_dir}/DetourCrowd/Include")
target_include_directories(recast_nav SYSTEM PRIVATE ${ENGINE_RECAST_INCLUDE})
target_compile_features(recast_nav PRIVATE cxx_std_17)
# Upstream memsets dtMeshTile (Clang 20+ -Wnontrivial-memcall): third-party only,
# like the miniaudio diagnostic; engine code keeps the full warning policy.
include(CheckCXXCompilerFlag)
check_cxx_compiler_flag(-Wno-nontrivial-memcall ENGINE_HAS_NONTRIVIAL_MEMCALL_WARNING)
if(ENGINE_HAS_NONTRIVIAL_MEMCALL_WARNING)
    target_compile_options(recast_nav PRIVATE -Wno-nontrivial-memcall)
endif()
set_target_properties(recast_nav PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(ENGINE_ENABLE_SANITIZERS)
    target_compile_options(recast_nav PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
endif()
if(ENGINE_ENABLE_TSAN)
    target_compile_options(recast_nav PRIVATE -fsanitize=thread -fno-omit-frame-pointer)
endif()
