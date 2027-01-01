cmake_minimum_required(VERSION 3.21)

# BUILD-001: CMake 3.21 is the documented minimum. Presets (CMakePresets.json)
# and the relocated package-consumer validation require 3.19/3.21 features; the
# old 3.15 floor is superseded (see docs/development.md).
project(GameEngine VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

# ---------------------------------------------------------------------------
# Options
# ---------------------------------------------------------------------------
option(ENGINE_BUILD_DESKTOP      "Build the full desktop engine"            ON)
option(ENGINE_BUILD_TESTS        "Build the engine test suite"             ON)
option(ENGINE_BUILD_SANDBOX      "Build the Sandbox sample application"    ON)
option(ENGINE_BUILD_BENCHMARKS   "Build the FoundationBench benchmark"     OFF)
option(ENGINE_ENABLE_SANITIZERS  "Enable ASan+UBSan on all engine targets" OFF)
option(ENGINE_WARNINGS_AS_ERRORS "Treat compiler warnings as errors"       OFF)
option(ENGINE_ENABLE_TSAN "Enable ThreadSanitizer (separate from ASan)" OFF)
if(ENGINE_ENABLE_TSAN AND ENGINE_ENABLE_SANITIZERS)
    message(FATAL_ERROR "TSan and ASan require separate builds")
endif()
option(ENGINE_ENABLE_INSTALL     "Generate install/export rules"           ON)
# P19: Dear ImGui developer tools. Development-only: never installed, never
# linked by the Engine library; shipping builds leave this OFF.
option(ENGINE_BUILD_DEVUI        "Build the optional DevUI developer tools" OFF)
# ENG-P0-001 (F09, #18): linking the C++ runtime statically into the shipped
# samples is a packaging choice, not a build requirement. It needs the static
# runtime archive (Fedora/RHEL: the libstdc++-static package), so it is off by
# default and probed at configure time when requested.
option(ENGINE_STATIC_CXX_RUNTIME
    "Link libstdc++/libgcc statically into the sample games for relocatable Linux packages" OFF)

# REL-001: static-library distribution only. Shared builds are intentionally
# unsupported until symbol export policies exist; fail fast instead.
if(BUILD_SHARED_LIBS)
    message(FATAL_ERROR
        "GameEngine 0.1.0 supports static linking only. Shared-library builds "
        "require a symbol export policy that does not exist yet. "
        "Re-configure with -DBUILD_SHARED_LIBS=OFF.")
endif()

function(engine_apply_warnings target)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PRIVATE
            -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow)
        if(ENGINE_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE -Werror)
        endif()
    elseif(MSVC)
        target_compile_options(${target} PRIVATE /W4)
        if(ENGINE_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE /WX)
        endif()
    endif()
endfunction()

function(engine_apply_sanitizers target)
    if(ENGINE_ENABLE_TSAN)
        target_compile_options(${target} PUBLIC -fsanitize=thread -fno-omit-frame-pointer)
        target_link_options(${target} PUBLIC -fsanitize=thread)
    endif()
    if(ENGINE_ENABLE_SANITIZERS)
        if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
            target_compile_options(${target} PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
            target_link_options(${target} PUBLIC -fsanitize=address,undefined)
        else()
            message(FATAL_ERROR "ENGINE_ENABLE_SANITIZERS requires GCC or Clang")
        endif()
    endif()
endfunction()

# P13: deterministic replays. Fixed-step simulation code must not be contracted
# into fused multiply-adds, which some targets (e.g. arm64) would otherwise use,
# so a recording produces the same per-tick results across compilers/targets.
function(engine_apply_determinism target)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PRIVATE -ffp-contract=off)
    elseif(MSVC)
        target_compile_options(${target} PRIVATE /fp:precise)
    endif()
endfunction()

# ENG-P2-002: standalone fixed-step scheduling and action data. Configure it
# before desktop dependency discovery so a simulation-only SDK builds offline.
add_library(Simulation STATIC
    src/Engine/Core/SimulationHost.cpp
    src/Engine/Input/ActionFrame.cpp)
add_library(GameEngine::Simulation ALIAS Simulation)
target_compile_features(Simulation PUBLIC cxx_std_17)
target_include_directories(Simulation PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
engine_apply_warnings(Simulation)
engine_apply_sanitizers(Simulation)
engine_apply_determinism(Simulation)

if(ENGINE_BUILD_TESTS)
    enable_testing()
    add_executable(SimulationContractTests tests/contracts/headless/SimulationTests.cpp)
    target_link_libraries(SimulationContractTests PRIVATE GameEngine::Simulation)
    engine_apply_warnings(SimulationContractTests)
    add_test(NAME simulation-headless COMMAND SimulationContractTests)
    set_tests_properties(simulation-headless PROPERTIES LABELS "unit;contracts" TIMEOUT 30)
endif()

if(ENGINE_ENABLE_INSTALL)
    install(TARGETS Simulation EXPORT SimulationTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
    install(EXPORT SimulationTargets
        NAMESPACE GameEngine::
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/GameEngine)

    # P02: while in 0.x, a consumer built against 0.1 must not silently accept
    # a future 0.2 package. Revisit this at 1.0.0.
    write_basic_package_version_file(
        ${CMAKE_CURRENT_BINARY_DIR}/GameEngineConfigVersion.cmake
        VERSION ${PROJECT_VERSION}
        COMPATIBILITY SameMinorVersion)

    configure_package_config_file(
        cmake/GameEngineConfig.cmake.in
        ${CMAKE_CURRENT_BINARY_DIR}/GameEngineConfig.cmake
        INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/GameEngine)

    install(FILES
        ${CMAKE_CURRENT_BINARY_DIR}/GameEngineConfig.cmake
        ${CMAKE_CURRENT_BINARY_DIR}/GameEngineConfigVersion.cmake
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/GameEngine)

    # P02/P07: keep the licence and attribution with the installed package.
    install(FILES
        ${CMAKE_CURRENT_SOURCE_DIR}/LICENSE
        ${CMAKE_CURRENT_SOURCE_DIR}/THIRD_PARTY.md
        ${CMAKE_CURRENT_SOURCE_DIR}/CHANGELOG.md
        DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/GameEngine)

    if(NOT ENGINE_BUILD_DESKTOP)
        install(FILES include/Engine/Core/SimulationHost.hpp
            DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/Engine/Core)
        install(FILES include/Engine/Input/ActionFrame.hpp
            DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/Engine/Input)
    endif()
endif()

if(NOT ENGINE_BUILD_DESKTOP)
    return()
endif()

enable_language(C)

if(ENGINE_STATIC_CXX_RUNTIME)
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR NOT CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang)$")
        message(FATAL_ERROR
            "ENGINE_STATIC_CXX_RUNTIME=ON is supported only for Linux GCC/Clang builds "
            "(compiler: ${CMAKE_CXX_COMPILER_ID}, system: ${CMAKE_SYSTEM_NAME}). "
            "Re-configure with -DENGINE_STATIC_CXX_RUNTIME=OFF.")
    endif()
    if(ENGINE_ENABLE_SANITIZERS OR ENGINE_ENABLE_TSAN)
        message(FATAL_ERROR
            "ENGINE_STATIC_CXX_RUNTIME=ON is a packaging option and cannot be combined with "
            "sanitizers, which require the shared C++ runtime.")
    endif()
    # Re-probe on every configure so installing the archive is picked up.
    include(CheckCXXSourceCompiles)
    unset(ENGINE_HAVE_STATIC_CXX_RUNTIME CACHE)
    set(CMAKE_REQUIRED_LINK_OPTIONS -static-libstdc++ -static-libgcc)
    set(CMAKE_REQUIRED_QUIET ON)
    check_cxx_source_compiles([=[
        #include <stdexcept>
        #include <string>
        int main(int argc, char **) {
            try { if (argc > 99) throw std::runtime_error(std::string("x")); }
            catch (const std::exception &) { return 1; }
            return 0;
        }
    ]=] ENGINE_HAVE_STATIC_CXX_RUNTIME)
    unset(CMAKE_REQUIRED_LINK_OPTIONS)
    unset(CMAKE_REQUIRED_QUIET)
    if(NOT ENGINE_HAVE_STATIC_CXX_RUNTIME)
        message(FATAL_ERROR
            "ENGINE_STATIC_CXX_RUNTIME=ON, but a test program could not be linked with "
            "-static-libstdc++ -static-libgcc: the static C++ runtime archive (libstdc++.a) "
            "is missing for ${CMAKE_CXX_COMPILER}.\n"
            "  Fedora/RHEL/CentOS: sudo dnf install libstdc++-static\n"
            "  Debian/Ubuntu: install the g++/libstdc++-dev package matching the compiler\n"
            "  Arch: the gcc package provides it\n"
            "Or re-configure with -DENGINE_STATIC_CXX_RUNTIME=OFF (the default) to link the "
            "system C++ runtime; see docs/getting-started.md.")
    endif()
    message(STATUS "Sample games link the C++ runtime statically (ENGINE_STATIC_CXX_RUNTIME)")
endif()

# ---------------------------------------------------------------------------
# Dependencies (all fail at configure time with the missing package named)
# ---------------------------------------------------------------------------
find_package(Threads REQUIRED)
find_package(OpenGL REQUIRED)
# ENG-P0-006: macOS marks the system OpenGL headers deprecated; GLFW's header
# (used by the fake platform in tests) includes them. The engine loads GL
# through glad, so the deprecation notice is not actionable here.
if(APPLE)
    add_compile_definitions(GL_SILENCE_DEPRECATION)
endif()
find_package(glfw3 3.3 REQUIRED)
if(WIN32)
    # A GLFW DLL package (vcpkg x64-windows) exports GLFW_DLL, which declares
    # every GLFW function dllimport. The tests' fake platform defines those
    # functions itself, so that is C4273, and the engine's __imp_glfw*
    # references then pull in the import library and clash with the fakes
    # (LNK2005). GLFW exports functions only, so ordinary calls, resolved by
    # the import library's thunks, are equivalent for the real executables.
    get_target_property(engine_glfw_definitions glfw INTERFACE_COMPILE_DEFINITIONS)
    if(engine_glfw_definitions)
        list(REMOVE_ITEM engine_glfw_definitions GLFW_DLL)
        set_target_properties(glfw PROPERTIES
            INTERFACE_COMPILE_DEFINITIONS "${engine_glfw_definitions}")
    endif()
endif()
include(JoltDependency)
include(LuaDependency)
include(RecastDependency)
if(ENGINE_BUILD_DEVUI)
    include(ImGuiDependency)
endif()

# P05: vendored GL 3.3 core loader. It is a private implementation detail; no
# glad/GLFW/GL header is exposed by the public engine headers.
add_library(glad OBJECT third_party/glad/src/gl.c)
target_include_directories(glad PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/third_party/glad/include)

# P07: vendored image/JSON decoders are private object libraries so their
# third-party headers do not inherit the engine's warning policy.
add_library(stb_image OBJECT src/Engine/Assets/StbImageImpl.cpp)
target_include_directories(stb_image PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Engine/Assets)

add_library(cgltf OBJECT src/Engine/Render3D/CgltfImpl.c)
target_include_directories(cgltf PRIVATE third_party/cgltf)

add_library(json_parser OBJECT src/Engine/Assets/PicoJsonImpl.cpp)
target_include_directories(json_parser PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/picojson
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Engine/Assets)

# The parser objects are deliberately outside the warning policy, but they must
# be instrumented when ASan/UBSan is enabled: malformed assets exercise them.
if(ENGINE_ENABLE_SANITIZERS AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(stb_image PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_compile_options(json_parser PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_compile_options(cgltf PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
elseif(ENGINE_ENABLE_SANITIZERS)
    message(FATAL_ERROR "ENGINE_ENABLE_SANITIZERS requires GCC or Clang")
endif()

add_library(miniaudio OBJECT src/Engine/Audio/MiniaudioImpl.cpp)
target_include_directories(miniaudio PRIVATE third_party/miniaudio)
# Upstream's pointer-overflow guard has a tautological comparison under Clang.
# Keep that diagnostic outside authored code, like other vendored decoder warnings.
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    target_compile_options(miniaudio PRIVATE -Wno-tautological-compare)
endif()
if(ENGINE_ENABLE_SANITIZERS)
    target_compile_options(miniaudio PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
endif()
if(ENGINE_ENABLE_TSAN)
    foreach(parser IN ITEMS stb_image json_parser cgltf)
        target_compile_options(${parser} PRIVATE -fsanitize=thread -fno-omit-frame-pointer)
    endforeach()
    target_compile_options(miniaudio PRIVATE -fsanitize=thread -fno-omit-frame-pointer)
endif()

# ---------------------------------------------------------------------------
# Compiler settings for desktop sources (BUILD-001)
# ---------------------------------------------------------------------------
if(MSVC)
    # Limit the CRT exception to sources using getenv or _wfopen on Windows.
    # Keep deprecation diagnostics active in other targets and public headers.
    set_property(SOURCE
        src/Engine/Assets/AssetManager.cpp
        src/Engine/Gameplay/SaveGame.cpp
        src/Engine/Tests/GameplayTest.cpp
        src/Engine/Tests/SceneTest.cpp
        tests/animation3d/Animation3DImages.cpp
        tests/graphics/WindowLifecycle.cpp
        tests/platformer/PlaythroughTest.cpp
        tests/render/RenderTests.cpp
        tests/render2d/Render2DTests.cpp
        tests/render3d/Render3DTests.cpp
        tests/devui/DevUIRenderTests.cpp
        tests/hotreload/HotReloadGraphicsTests.cpp
        tests/scene3d/PlaythroughTest.cpp
        tests/streaming/StreamingImages.cpp
        tests/render3d/AdvancedImages.cpp
        samples/OpenWorld/main.cpp
        APPEND PROPERTY COMPILE_DEFINITIONS _CRT_SECURE_NO_WARNINGS)
endif()

if(WIN32)
    # AssetManager includes windows.h and calls numeric_limits<T>::max().
    set_property(SOURCE src/Engine/Assets/AssetManager.cpp
        APPEND PROPERTY COMPILE_DEFINITIONS NOMINMAX)
endif()

# ---------------------------------------------------------------------------
# Engine library (static)
# ---------------------------------------------------------------------------
set(ENGINE_SOURCES
    src/Engine/Navigation/NavMesh.cpp
    src/Engine/Navigation/Crowd.cpp
    src/Engine/Navigation/TileStreamer.cpp
    src/Engine/AI/BehaviorTree.cpp
    src/Engine/AI/Traffic.cpp
    src/Engine/Animation/IK.cpp
    src/Engine/Jobs/JobSystem.cpp
    src/Engine/Scripting/LuaRuntime.cpp
    src/Engine/World/Terrain.cpp
    src/Engine/World/CellCooking.cpp
    src/Engine/World/WorldStreaming.cpp
    src/Engine/Assets/DecodedAsset.cpp
    src/Engine/Assets/PackedArchive.cpp
    src/Engine/Assets/AsyncAssetLoader.cpp
    src/Engine/Physics3D/World.cpp
    src/Engine/Render3D/GltfLoader.cpp
    src/Engine/Render3D/Renderer3D.cpp
    src/Engine/Render3D/LightClusters.cpp
    src/Engine/Render3D/OcclusionCulling.cpp
    src/Engine/Render3D/Atmosphere.cpp
    src/Engine/Physics2D/World.cpp
    src/Engine/Gameplay/CharacterController.cpp
    src/Engine/Gameplay/CameraFollow.cpp
    src/Engine/Gameplay/GameStateStack.cpp
    src/Engine/Gameplay/SaveGame.cpp
    src/Engine/Animation/SkeletalAnimation.cpp
    src/Engine/Animation/SpriteAnimation.cpp
    src/Engine/UI/Canvas.cpp
    src/Engine/UI/UIRenderer.cpp
    src/Engine/Render2D/ParticleEmitter.cpp
    src/Engine/Input/ActionMap.cpp
    src/Engine/Input/ActionRecording.cpp
    src/Engine/Input/InputNames.cpp
    src/Engine/Audio/AudioSystem.cpp
    src/Engine/Audio/AcousticOcclusion.cpp
    src/Engine/Assets/AssetManager.cpp
    src/Engine/Assets/CheckedValue.cpp
    src/Engine/Assets/JsonAsset.cpp
    src/Engine/Core/Application.cpp
    src/Engine/Core/Log.cpp
    src/Engine/Core/LogHistory.cpp
    src/Engine/Core/Profiler.cpp
    src/Engine/Assets/HotReload.cpp
    src/Engine/Platform/Window.cpp
    src/Engine/Render2D/Camera2D.cpp
    src/Engine/Render2D/DebugDraw.cpp
    src/Engine/Render2D/SpriteBatch.cpp
    src/Engine/Render2D/TextRenderer.cpp
    src/Engine/Render2D/TiledLoader.cpp
    src/Engine/Render2D/Tilemap.cpp
    src/Engine/Render/Framebuffer.cpp
    src/Engine/Render/GpuTimer.cpp
    src/Engine/Scene/Scene.cpp
    src/Engine/Scene/SceneManager.cpp
    src/Engine/Scene/SceneSerializer.cpp
    src/Engine/Render/GlUtil.cpp
    src/Engine/Render/IndexBuffer.cpp
    src/Engine/Render/RenderCounters.cpp
    src/Engine/Render/RenderDevice.cpp
    src/Engine/Render/RenderTypes.cpp
    src/Engine/Render/Shader.cpp
    src/Engine/Render/Texture2D.cpp
    src/Engine/Render/VertexBuffer.cpp
    src/Engine/Input/InputSystem.cpp
    src/Engine/Input/Keyboard.cpp
    src/Engine/Input/Mouse.cpp
    src/Engine/Input/Gamepad.cpp
    src/Engine/Memory/LinearAllocator.cpp
    src/Engine/Memory/PoolAllocator.cpp
    src/Engine/Memory/Memory.cpp
)

add_library(Engine STATIC ${ENGINE_SOURCES} $<TARGET_OBJECTS:glad> $<TARGET_OBJECTS:stb_image> $<TARGET_OBJECTS:json_parser> $<TARGET_OBJECTS:miniaudio> $<TARGET_OBJECTS:cgltf>)
add_library(GameEngine::Engine ALIAS Engine)
target_compile_features(Engine PUBLIC cxx_std_17)
target_include_directories(Engine PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/glad/include
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/font8x8
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/miniaudio
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/cgltf)

target_include_directories(Engine
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

# P05: platform and graphics libraries are implementation details. Public
# headers expose only engine-owned types; static-link consumers still receive
# the link-only dependencies through the package configuration.
target_link_libraries(Engine
    PUBLIC GameEngine::Simulation
    PRIVATE Jolt glfw OpenGL::GL Threads::Threads ${CMAKE_DL_LIBS}
)

target_sources(Engine PRIVATE $<TARGET_OBJECTS:lua_vm> $<TARGET_OBJECTS:recast_nav>)
target_include_directories(Engine SYSTEM PRIVATE ${ENGINE_RECAST_INCLUDE})
target_include_directories(Engine SYSTEM BEFORE PRIVATE ${ENGINE_JOLT_COMPAT_INCLUDE} ${jolt_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/third_party/lua/src)
engine_apply_warnings(Engine)
engine_apply_sanitizers(Engine)

engine_apply_determinism(Engine)

# P19: optional developer tools. Links the engine and ImGui; the engine never
# links back, so Engine and shipping builds stay ImGui-free.
if(ENGINE_BUILD_DEVUI)
    add_library(DevUI STATIC src/DevUI/DevTools.cpp)
    add_library(GameEngine::DevUI ALIAS DevUI)
    target_link_libraries(DevUI PUBLIC Engine PRIVATE imgui)
    target_compile_definitions(DevUI INTERFACE ENGINE_HAS_DEVUI=1)
    engine_apply_warnings(DevUI)
    engine_apply_sanitizers(DevUI)
endif()

# ---------------------------------------------------------------------------
# Test executable + CTest registration (TEST-001: tests are never embedded in
# the runtime library; failures must surface as nonzero process exit codes)
# ---------------------------------------------------------------------------
if(ENGINE_BUILD_TESTS)
    add_executable(EngineTests
        src/Engine/Tests/TestMain.cpp
        src/Engine/Tests/AssetTest.cpp
        src/Engine/Tests/SceneTest.cpp
        src/Engine/Tests/CameraTest.cpp
        src/Engine/Tests/GameplayTest.cpp
        src/Engine/Tests/IntegrationTest.cpp
        src/Engine/Tests/LinearAllocatorTest.cpp
        src/Engine/Tests/PoolAllocatorTest.cpp
        src/Engine/Tests/ScopeTest.cpp
        src/Engine/Tests/StressTest.cpp
        src/Engine/Tests/InputTest.cpp
        src/Engine/Tests/ApplicationTest.cpp
        src/Engine/Tests/LogTest.cpp
        src/Engine/Tests/DevToolsCoreTest.cpp
        src/Engine/Tests/FakePlatform.cpp
        src/Engine/Tests/AllocationProbe.cpp
        src/Engine/Testing/TestSeams.cpp
    )
    # The deterministic fake platform includes the real GLFW header for its
    # types/constants, so the test target still needs the build-only include
    # path. This is not part of the public engine target.
    target_link_libraries(EngineTests PRIVATE Engine glfw)
    target_include_directories(EngineTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_compile_definitions(EngineTests PRIVATE ENGINE_TESTING=1)
    engine_apply_warnings(EngineTests)
    engine_apply_sanitizers(EngineTests)

    # P03: the death test must abort after emitting the fatal message. The
    # CMake wrapper checks both the nonzero exit and the captured output.
    add_executable(EngineAssertionTest src/Engine/Tests/AssertionDeathTest.cpp)
    target_link_libraries(EngineAssertionTest PRIVATE Engine)
    engine_apply_warnings(EngineAssertionTest)
    engine_apply_sanitizers(EngineAssertionTest)

    # The runner is deterministic and headless: EngineTests links the fake
    # platform, so one CTest registration covers memory, input, and
    # application cases. A second registration would run the same cases.
    add_test(NAME engine-tests
        COMMAND EngineTests
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    set_tests_properties(engine-tests PROPERTIES TIMEOUT 30 LABELS unit)

    # P01: real-platform lifecycle regression. EngineTests deliberately links
    # the fake GLFW double; this executable links the real library and creates
    # and destroys a window plus GL context 100 times. CI runs it under Xvfb;
    # without a display it exits 77, which CTest records as a skip.
    add_executable(GraphicsLifecycleTest tests/graphics/WindowLifecycle.cpp)
    target_link_libraries(GraphicsLifecycleTest PRIVATE Engine)
    engine_apply_warnings(GraphicsLifecycleTest)
    engine_apply_sanitizers(GraphicsLifecycleTest)

    add_test(NAME graphics-window-lifecycle
        COMMAND GraphicsLifecycleTest
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    set_tests_properties(graphics-window-lifecycle PROPERTIES
        TIMEOUT 120
        LABELS graphics
        SKIP_RETURN_CODE 77)

    add_test(NAME engine-assertion-failure
        COMMAND ${CMAKE_COMMAND}
            -DTEST_EXECUTABLE=$<TARGET_FILE:EngineAssertionTest>
            -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/ExpectAssertionFailure.cmake)
    set_tests_properties(engine-assertion-failure PROPERTIES TIMEOUT 30 LABELS unit)

    # P06: real-context image tests. CI runs this on Mesa llvmpipe under Xvfb
    # with LIBGL_ALWAYS_SOFTWARE=1; a machine without a display skips (77).
    add_executable(RenderTests tests/render/RenderTests.cpp)
    target_link_libraries(RenderTests PRIVATE Engine)
    # ENG-P3-001: the state-hygiene checks query GL directly (test-only).
    target_include_directories(RenderTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/glad/include)
    engine_apply_warnings(RenderTests)
    engine_apply_sanitizers(RenderTests)

    add_test(NAME render-core
        COMMAND RenderTests
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    set_tests_properties(render-core PROPERTIES
        TIMEOUT 60
        LABELS "graphics;render"
        SKIP_RETURN_CODE 77)

    # P19: DevUI tests, only in builds that include the developer tools.
    if(ENGINE_BUILD_DEVUI)
        add_executable(DevUITests tests/devui/DevUITests.cpp src/Engine/Tests/FakePlatform.cpp)
        # Links the fake GLFW double; imgui is linked directly to inspect the
        # tools' context (widget lookup by ID) from the test.
        target_link_libraries(DevUITests PRIVATE DevUI imgui glfw)
        target_include_directories(DevUITests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
        target_compile_definitions(DevUITests PRIVATE ENGINE_TESTING=1)
        engine_apply_warnings(DevUITests)
        engine_apply_sanitizers(DevUITests)
        add_test(NAME devui-headless COMMAND DevUITests)
        set_tests_properties(devui-headless PROPERTIES TIMEOUT 120 LABELS "unit;devui")

        # Gate B8: the inspector edits and saves the Lantern Yard level and
        # hot reload applies it (needs the sample library).
        if(ENGINE_BUILD_SANDBOX)
            add_executable(DevUIScene3DTests tests/devui/DevUIScene3DTests.cpp
                src/Engine/Tests/FakePlatform.cpp)
            target_link_libraries(DevUIScene3DTests PRIVATE DevUI imgui Scene3DCore glfw)
            target_include_directories(DevUIScene3DTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
            target_compile_definitions(DevUIScene3DTests PRIVATE ENGINE_TESTING=1
                SCENE3D_ASSET_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/samples/Scene3D/assets")
            engine_apply_warnings(DevUIScene3DTests)
            engine_apply_sanitizers(DevUIScene3DTests)
            add_test(NAME devui-scene3d-inspector COMMAND DevUIScene3DTests)
            set_tests_properties(devui-scene3d-inspector PROPERTIES
                TIMEOUT 120 LABELS "unit;devui;scene3d")
        endif()

        add_executable(DevUIRenderTests tests/devui/DevUIRenderTests.cpp)
        target_link_libraries(DevUIRenderTests PRIVATE DevUI)
        engine_apply_warnings(DevUIRenderTests)
        engine_apply_sanitizers(DevUIRenderTests)
        add_test(NAME devui-render COMMAND DevUIRenderTests)
        set_tests_properties(devui-render PROPERTIES
            TIMEOUT 60
            LABELS "graphics;devui"
            SKIP_RETURN_CODE 77)
    endif()

    # P19: hot-reload round trip on a real context (texture + shader, no leaks).
    add_executable(HotReloadGraphicsTests tests/hotreload/HotReloadGraphicsTests.cpp)
    target_link_libraries(HotReloadGraphicsTests PRIVATE Engine)
    engine_apply_warnings(HotReloadGraphicsTests)
    engine_apply_sanitizers(HotReloadGraphicsTests)
    add_test(NAME hot-reload-graphics
        COMMAND HotReloadGraphicsTests
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    set_tests_properties(hot-reload-graphics PROPERTIES
        TIMEOUT 60
        LABELS "graphics;hotreload"
        SKIP_RETURN_CODE 77)

    # P08: sprite/camera/text/debug/tilemap/Tiled-image tests and stress scene.
    add_executable(Render2DTests tests/render2d/Render2DTests.cpp)
    target_link_libraries(Render2DTests PRIVATE Engine)
    engine_apply_warnings(Render2DTests)
    engine_apply_sanitizers(Render2DTests)

    add_test(NAME render2d-core
        COMMAND Render2DTests
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    set_tests_properties(render2d-core PROPERTIES
        TIMEOUT 120
        LABELS "graphics;render2d"
        SKIP_RETURN_CODE 77)

    foreach(subsystem IN ITEMS Physics2D Audio)
        string(TOLOWER ${subsystem} testdir)
        add_executable(${subsystem}Tests tests/${testdir}/${subsystem}Tests.cpp)
        target_link_libraries(${subsystem}Tests PRIVATE Engine)
        engine_apply_warnings(${subsystem}Tests)
        engine_apply_sanitizers(${subsystem}Tests)
        add_test(NAME ${testdir} COMMAND ${subsystem}Tests)
        set_tests_properties(${testdir} PROPERTIES LABELS "unit;${testdir}"
            WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} TIMEOUT 120)
    endforeach()

    if(ENGINE_BUILD_SANDBOX)
        # P13: recorded-input playthrough of both levels through the fake
        # platform (keyboard events -> InputSystem -> ActionMap -> game).
        add_executable(PlatformerPlaythrough
            tests/platformer/PlaythroughTest.cpp
            src/Engine/Tests/FakePlatform.cpp
            src/Engine/Testing/TestSeams.cpp)
        target_link_libraries(PlatformerPlaythrough PRIVATE PlatformerCore glfw)
        target_include_directories(PlatformerPlaythrough PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
        target_compile_definitions(PlatformerPlaythrough PRIVATE ENGINE_TESTING=1
            PLATFORMER_ASSET_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/samples/Platformer2D/assets"
            PLATFORMER_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/platformer")
        engine_apply_warnings(PlatformerPlaythrough)
        engine_apply_sanitizers(PlatformerPlaythrough)
        add_test(NAME platformer-playthrough COMMAND PlatformerPlaythrough)
        set_tests_properties(platformer-playthrough PROPERTIES
            LABELS "unit;platformer" TIMEOUT 600
            WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

        # Real window, GL context, renderer, and audio mixer replaying the
        # bundled demo to victory; the per-tick hash must match the recording
        # and every GPU/asset/voice/memory counter must return to zero.
        # The tutorial quotes samples/TutorialPlatformer verbatim; fail on drift.
        find_package(Python3 COMPONENTS Interpreter QUIET)
        if(Python3_Interpreter_FOUND)
            add_test(NAME tutorial-snippets
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/scripts/check_tutorial.py)
            set_tests_properties(tutorial-snippets PROPERTIES LABELS "unit;docs" TIMEOUT 30)
        endif()
        if(UNIX AND NOT APPLE)
            # Skips (77) like the other graphics tests when no display exists.
            add_test(NAME tutorial-platformer-smoke
                COMMAND sh -c "if [ -z \"$DISPLAY$WAYLAND_DISPLAY\" ]; then exit 77; fi; exec \"$0\" --frames 60"
                        $<TARGET_FILE:TutorialPlatformer>)
            set_tests_properties(tutorial-platformer-smoke PROPERTIES
                LABELS "graphics;platformer" TIMEOUT 60 SKIP_RETURN_CODE 77)
            add_test(NAME tutorial-3d-smoke
                COMMAND sh -c "if [ -z \"$DISPLAY$WAYLAND_DISPLAY\" ]; then exit 77; fi; exec \"$0\" --frames 60"
                        $<TARGET_FILE:Tutorial3D>)
            set_tests_properties(tutorial-3d-smoke PROPERTIES
                LABELS "graphics;scene3d" TIMEOUT 60 SKIP_RETURN_CODE 77)
        endif()

        add_test(NAME platformer-replay-graphics
            COMMAND Platformer2D --skip-without-display --demo --exit-on-victory
                    --check-resources --null-audio --uncapped --size 640x360)
        set_tests_properties(platformer-replay-graphics PROPERTIES
            LABELS "graphics;platformer" TIMEOUT 600 SKIP_RETURN_CODE 77)

        # The --perf-report JSON writer is otherwise only exercised by the CI
        # frame-time step, which never reads the file it produced. This validates
        # the schema and the A10 contract on a real report, and runs the
        # validator's own negative controls.
        if(Python3_Interpreter_FOUND)
            add_test(NAME frame-report-schema
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/scripts/check_frame_report.py
                        --self-test)
            set_tests_properties(frame-report-schema PROPERTIES
                LABELS "unit;docs" TIMEOUT 30
                WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
        endif()

        # P18 / Gate B: Lantern Yard playthrough through the fake platform
        # (real Jolt physics, skeletal animation and gameplay; no GL).
        add_executable(Scene3DPlaythrough
            tests/scene3d/PlaythroughTest.cpp
            src/Engine/Tests/FakePlatform.cpp
            src/Engine/Testing/TestSeams.cpp)
        target_link_libraries(Scene3DPlaythrough PRIVATE Scene3DCore glfw)
        target_include_directories(Scene3DPlaythrough PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
        target_compile_definitions(Scene3DPlaythrough PRIVATE ENGINE_TESTING=1
            SCENE3D_ASSET_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/samples/Scene3D/assets"
            SCENE3D_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/scene3d")
        engine_apply_warnings(Scene3DPlaythrough)
        engine_apply_sanitizers(Scene3DPlaythrough)
        add_test(NAME scene3d-playthrough COMMAND Scene3DPlaythrough)
        set_tests_properties(scene3d-playthrough PROPERTIES
            LABELS "unit;scene3d" TIMEOUT 900
            WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

        # Real window, GL context, Renderer3D and mixer replaying the bundled
        # demo to victory with outcome and resource checks; --exact-hash opts
        # into the owner-host recorded hash.
        # Validate the new writer during the existing replay, with a fresh
        # destination and the same no-display skip behavior.
        if(Python3_Interpreter_FOUND)
            add_test(NAME scene3d-replay-graphics COMMAND ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/scripts/check_scene3d_frame_report.py
                --run-sample $<TARGET_FILE:Scene3D>)
        else()
            add_test(NAME scene3d-replay-graphics
                COMMAND Scene3D --skip-without-display --demo --exit-on-victory
                        --check-resources --null-audio --uncapped --size 640x360)
        endif()
        add_executable(Scene3DPerformanceReportTests tests/scene3d/PerformanceReportTests.cpp)
        target_include_directories(Scene3DPerformanceReportTests PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/samples/Scene3D)
        engine_apply_warnings(Scene3DPerformanceReportTests)
        engine_apply_sanitizers(Scene3DPerformanceReportTests)
        add_test(NAME scene3d-performance-report COMMAND Scene3DPerformanceReportTests)
        set_tests_properties(scene3d-performance-report PROPERTIES
            LABELS "unit;scene3d" TIMEOUT 30)
        set_tests_properties(scene3d-replay-graphics PROPERTIES
            LABELS "graphics;scene3d" TIMEOUT 900 SKIP_RETURN_CODE 77)
    endif()

    add_executable(Animation3DImages tests/animation3d/Animation3DImages.cpp)
    target_link_libraries(Animation3DImages PRIVATE Engine)
    engine_apply_warnings(Animation3DImages)
    engine_apply_sanitizers(Animation3DImages)
    add_test(NAME animation3d-images COMMAND Animation3DImages)
    set_tests_properties(animation3d-images PROPERTIES LABELS "graphics;animation3d" TIMEOUT 180 SKIP_RETURN_CODE 77 WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    add_executable(Animation3DTests tests/animation3d/Animation3DTests.cpp)
    target_link_libraries(Animation3DTests PRIVATE Engine)
    engine_apply_warnings(Animation3DTests)
    engine_apply_sanitizers(Animation3DTests)
    add_test(NAME animation3d COMMAND Animation3DTests)
    set_tests_properties(animation3d PROPERTIES LABELS "unit;animation3d" TIMEOUT 120 WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    add_executable(Physics3DTests tests/physics3d/Physics3DTests.cpp)
    target_link_libraries(Physics3DTests PRIVATE Engine)
    engine_apply_warnings(Physics3DTests)
    engine_apply_sanitizers(Physics3DTests)
    engine_apply_determinism(Physics3DTests)
    add_test(NAME physics3d COMMAND Physics3DTests)
    set_tests_properties(physics3d PROPERTIES LABELS "unit;physics3d" TIMEOUT 180)
    # P23: wheeled-vehicle regression scenes (speed, jumps, slopes, collisions).
    add_executable(VehicleTests tests/vehicles/VehicleTests.cpp)
    target_link_libraries(VehicleTests PRIVATE Engine)
    engine_apply_warnings(VehicleTests)
    engine_apply_sanitizers(VehicleTests)
    engine_apply_determinism(VehicleTests)
    add_test(NAME vehicles COMMAND VehicleTests)
    set_tests_properties(vehicles PROPERTIES LABELS "unit;physics3d;vehicles" TIMEOUT 180)
    add_executable(NavigationTests tests/navigation/NavigationTests.cpp)
    target_link_libraries(NavigationTests PRIVATE Engine)
    engine_apply_warnings(NavigationTests)
    engine_apply_sanitizers(NavigationTests)
    add_test(NAME navigation COMMAND NavigationTests)
    set_tests_properties(navigation PROPERTIES LABELS "unit;navigation;ai" TIMEOUT 300)
    add_executable(AITests tests/ai/AITests.cpp)
    target_link_libraries(AITests PRIVATE Engine)
    engine_apply_warnings(AITests)
    engine_apply_sanitizers(AITests)
    add_test(NAME ai COMMAND AITests)
    set_tests_properties(ai PROPERTIES LABELS "unit;ai" TIMEOUT 300)
    add_executable(IKTests tests/animation3d/IKTests.cpp)
    target_link_libraries(IKTests PRIVATE Engine)
    engine_apply_warnings(IKTests)
    engine_apply_sanitizers(IKTests)
    add_executable(AdvancedRenderUnitTests tests/render3d/AdvancedUnitTests.cpp)
    target_link_libraries(AdvancedRenderUnitTests PRIVATE Engine)
    engine_apply_warnings(AdvancedRenderUnitTests)
    engine_apply_sanitizers(AdvancedRenderUnitTests)
    add_test(NAME render3d-advanced-unit COMMAND AdvancedRenderUnitTests)
    set_tests_properties(render3d-advanced-unit PROPERTIES LABELS "unit;render3d" TIMEOUT 120)
    add_executable(EnvironmentalAudioTests tests/audio/EnvironmentalAudioTests.cpp)
    target_link_libraries(EnvironmentalAudioTests PRIVATE Engine)
    engine_apply_warnings(EnvironmentalAudioTests)
    engine_apply_sanitizers(EnvironmentalAudioTests)
    add_test(NAME audio-environment COMMAND EnvironmentalAudioTests)
    set_tests_properties(audio-environment PROPERTIES LABELS "unit;audio" TIMEOUT 120)
    add_executable(AdvancedRenderImages tests/render3d/AdvancedImages.cpp)
    target_link_libraries(AdvancedRenderImages PRIVATE Engine)
    engine_apply_warnings(AdvancedRenderImages)
    engine_apply_sanitizers(AdvancedRenderImages)
    add_test(NAME render3d-advanced-images COMMAND AdvancedRenderImages)
    set_tests_properties(render3d-advanced-images PROPERTIES LABELS "graphics;render3d" TIMEOUT 300
        SKIP_RETURN_CODE 77 WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    add_test(NAME animation-ik COMMAND IKTests)
    set_tests_properties(animation-ik PROPERTIES LABELS "unit;animation3d;ai" TIMEOUT 120
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    add_executable(Render3DImportTests tests/render3d/ImportTests.cpp)
    target_link_libraries(Render3DImportTests PRIVATE Engine)
    engine_apply_warnings(Render3DImportTests)
    engine_apply_sanitizers(Render3DImportTests)
    add_test(NAME render3d-import COMMAND Render3DImportTests)
    set_tests_properties(render3d-import PROPERTIES LABELS "unit;render3d" TIMEOUT 120
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    add_executable(Render3DTests tests/render3d/Render3DTests.cpp)
    target_link_libraries(Render3DTests PRIVATE Engine)
    target_include_directories(Render3DTests PRIVATE third_party/glad/include)
    engine_apply_warnings(Render3DTests)
    engine_apply_sanitizers(Render3DTests)
    add_test(NAME render3d-images COMMAND Render3DTests)
    set_tests_properties(render3d-images PROPERTIES LABELS "graphics;render3d" TIMEOUT 180 SKIP_RETURN_CODE 77
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

    file(GLOB_RECURSE engine_headers CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/include/Engine/*.hpp")
    foreach(header IN LISTS engine_headers)
        file(RELATIVE_PATH relative "${CMAKE_CURRENT_SOURCE_DIR}/include" "${header}")
        string(MAKE_C_IDENTIFIER "${relative}" ident)
        set(source "${CMAKE_CURRENT_BINARY_DIR}/${ident}.cpp")
        file(WRITE "${source}" "#include <${relative}>\n")
        add_library(header_${ident} OBJECT "${source}")
        target_link_libraries(header_${ident} PRIVATE Engine)
        engine_apply_warnings(header_${ident})
    endforeach()

endif()

# ---------------------------------------------------------------------------
# Sandbox sample
# ---------------------------------------------------------------------------
if(ENGINE_BUILD_SANDBOX)
    add_executable(PhysicsAnimation3D samples/PhysicsAnimation3D/main.cpp)
    target_link_libraries(PhysicsAnimation3D PRIVATE Engine)
    target_compile_definitions(PhysicsAnimation3D PRIVATE SAMPLE_ASSET_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/tests/assets")
    engine_apply_warnings(PhysicsAnimation3D)
    engine_apply_sanitizers(PhysicsAnimation3D)
    # P15 renderer showcase (renamed from Scene3D in P18; Scene3D is now the
    # 3D vertical slice).
    # P24 per-feature GPU/CPU budget benchmark (needs a GL 3.3 context).
    add_executable(RenderFeatureBench benchmarks/RenderFeatureBench.cpp)
    target_link_libraries(RenderFeatureBench PRIVATE Engine)
    engine_apply_warnings(RenderFeatureBench)
    engine_apply_sanitizers(RenderFeatureBench)
    add_executable(RenderShowcase3D samples/RenderShowcase3D/main.cpp)
    target_link_libraries(RenderShowcase3D PRIVATE Engine)
    target_compile_definitions(RenderShowcase3D PRIVATE SCENE3D_ASSET_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/tests/assets/gltf")
    engine_apply_warnings(RenderShowcase3D)
    engine_apply_sanitizers(RenderShowcase3D)
    # P13: Lumen Leap, the Gate A 2D vertical slice. The game core is a library
    # so the fake-platform playthrough test runs exactly the shipped code.
    add_library(PlatformerCore STATIC samples/Platformer2D/PlatformerGame.cpp)
    target_include_directories(PlatformerCore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/samples/Platformer2D)
    target_link_libraries(PlatformerCore PUBLIC Engine)
    engine_apply_warnings(PlatformerCore)
    engine_apply_sanitizers(PlatformerCore)
    engine_apply_determinism(PlatformerCore)

    add_executable(Platformer2D samples/Platformer2D/main.cpp)
    target_link_libraries(Platformer2D PRIVATE PlatformerCore)
    target_include_directories(Platformer2D PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/samples/common)
    if(ENGINE_BUILD_DEVUI)
        target_link_libraries(Platformer2D PRIVATE DevUI) # P19: developer build only
    endif()
    engine_apply_warnings(Platformer2D)
    engine_apply_sanitizers(Platformer2D)
    # P13 packaging: non-system shared libraries are looked up in <exe>/lib.
    # ENG-P0-001: the C++ runtime is linked statically only when
    # ENGINE_STATIC_CXX_RUNTIME is ON (the `package` preset), after the
    # configure-time link probe above.
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        set_target_properties(Platformer2D PROPERTIES BUILD_RPATH "$ORIGIN/lib")
    endif()
    if(ENGINE_STATIC_CXX_RUNTIME)
        target_link_options(Platformer2D PRIVATE -static-libstdc++ -static-libgcc)
    endif()
    # Development builds resolve content exactly like a package: <exe>/assets.
    # A separate always-run target keeps the copy current even when the
    # executable itself does not relink.
    add_custom_target(PlatformerContent ALL
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_CURRENT_SOURCE_DIR}/samples/Platformer2D/assets
            $<TARGET_FILE_DIR:Platformer2D>/assets
        COMMENT "Syncing Platformer2D content")
    add_dependencies(Platformer2D PlatformerContent)

    # P18: Lantern Yard, the 3D vertical slice (Release Gate B). The game is a
    # library so headless playthrough tests run the same code.
    add_library(Scene3DCore STATIC samples/Scene3D/LanternGame.cpp)
    target_include_directories(Scene3DCore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/samples/Scene3D)
    target_link_libraries(Scene3DCore PUBLIC Engine)
    engine_apply_warnings(Scene3DCore)
    engine_apply_sanitizers(Scene3DCore)
    engine_apply_determinism(Scene3DCore)

    add_executable(Scene3D samples/Scene3D/main.cpp)
    target_link_libraries(Scene3D PRIVATE Scene3DCore)
    target_include_directories(Scene3D PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/samples/common)
    if(ENGINE_BUILD_DEVUI)
        target_link_libraries(Scene3D PRIVATE DevUI) # P19: developer build only
    endif()
    engine_apply_warnings(Scene3D)
    engine_apply_sanitizers(Scene3D)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        set_target_properties(Scene3D PROPERTIES BUILD_RPATH "$ORIGIN/lib")
    endif()
    if(ENGINE_STATIC_CXX_RUNTIME)
        target_link_options(Scene3D PRIVATE -static-libstdc++ -static-libgcc)
    endif()
    add_custom_target(Scene3DContent ALL
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_CURRENT_SOURCE_DIR}/samples/Scene3D/assets
            $<TARGET_FILE_DIR:Scene3D>/assets
        COMMENT "Syncing Scene3D content")
    add_dependencies(Scene3D Scene3DContent)

    # P18: the finished program from docs/tutorial-3d.md (uses the slice's content).
    add_executable(Tutorial3D samples/Tutorial3D/main.cpp)
    target_link_libraries(Tutorial3D PRIVATE Engine)
    target_compile_definitions(Tutorial3D PRIVATE
        TUTORIAL3D_ASSET_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/samples/Scene3D/assets")
    engine_apply_warnings(Tutorial3D)
    engine_apply_sanitizers(Tutorial3D)

    # P13: the finished program from docs/tutorial-platformer.md.
    add_executable(TutorialPlatformer samples/TutorialPlatformer/main.cpp)
    target_link_libraries(TutorialPlatformer PRIVATE Engine)
    engine_apply_warnings(TutorialPlatformer)
    engine_apply_sanitizers(TutorialPlatformer)

    add_executable(PhysicsAudio2D samples/PhysicsAudio2D/main.cpp)
    target_link_libraries(PhysicsAudio2D PRIVATE Engine)
    engine_apply_warnings(PhysicsAudio2D)
    engine_apply_sanitizers(PhysicsAudio2D)
    add_executable(Sandbox samples/Sandbox/main.cpp)
    target_link_libraries(Sandbox PRIVATE Engine)
    engine_apply_warnings(Sandbox)
    engine_apply_sanitizers(Sandbox)
endif()

# ---------------------------------------------------------------------------
# Benchmarks (PERF-001; separate from correctness tests, opt-in)
# ---------------------------------------------------------------------------
if(ENGINE_BUILD_BENCHMARKS)
    if(ENGINE_ENABLE_SANITIZERS)
        message(FATAL_ERROR "Benchmarks require an uninstrumented Release build")
    endif()
    add_executable(Physics2DBench benchmarks/Physics2DBench.cpp)
    target_link_libraries(Physics2DBench PRIVATE Engine)
    engine_apply_warnings(Physics2DBench)
    add_executable(FoundationBench benchmarks/FoundationBench.cpp)
    # The opt-in --null-lifecycle path queries GLFW platform hints directly.
    target_link_libraries(FoundationBench PRIVATE Engine glfw)

    engine_apply_warnings(FoundationBench)
endif()

# ---------------------------------------------------------------------------
# Install / export (REL-001)
# ---------------------------------------------------------------------------
if(ENGINE_ENABLE_INSTALL)
    install(TARGETS Engine Jolt
        EXPORT EngineTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})

    # DevUI is a development-only target and is never installed (P19).
    install(DIRECTORY include/Engine DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
        PATTERN "Tests" EXCLUDE
        PATTERN "DevUI" EXCLUDE)

    install(EXPORT EngineTargets
        FILE EngineTargets.cmake
        NAMESPACE GameEngine::
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/GameEngine)

    install(FILES
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/glad/LICENSE
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/glad/README.md
        DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/GameEngine/third_party/glad)
    install(FILES
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb/LICENSE
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb/README.md
        DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/GameEngine/third_party/stb)
    install(FILES
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/picojson/LICENSE
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/picojson/README.md
        DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/GameEngine/third_party/picojson)
    install(FILES
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/font8x8/LICENSE
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/font8x8/README.md
        DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/GameEngine/third_party/font8x8)
endif()

if(ENGINE_ENABLE_INSTALL)
    install(FILES third_party/miniaudio/LICENSE third_party/miniaudio/README.md
        third_party/miniaudio/stb_vorbis.c
        DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/GameEngine/third_party/miniaudio)
endif()

if(ENGINE_ENABLE_INSTALL)
    install(FILES third_party/cgltf/LICENSE third_party/cgltf/README.md
        DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/GameEngine/third_party/cgltf)
endif()

if(ENGINE_ENABLE_INSTALL)
    install(FILES third_party/jolt/LICENSE third_party/jolt/README.md
        DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/GameEngine/third_party/jolt)
endif()

add_executable(AssetCooker tools/AssetCooker/main.cpp)
target_link_libraries(AssetCooker PRIVATE Engine)
engine_apply_warnings(AssetCooker)
engine_apply_sanitizers(AssetCooker)
if(ENGINE_BUILD_TESTS)
    add_executable(JobTests tests/jobs/JobTests.cpp)
    target_link_libraries(JobTests PRIVATE Engine)
    engine_apply_warnings(JobTests)
    engine_apply_sanitizers(JobTests)
    add_test(NAME jobs-async COMMAND JobTests)
    set_tests_properties(jobs-async PROPERTIES LABELS "unit;jobs;streaming" TIMEOUT 120)
endif()

if(ENGINE_BUILD_TESTS)
    add_executable(StreamingTests tests/streaming/StreamingTests.cpp)
    target_link_libraries(StreamingTests PRIVATE Engine)
    engine_apply_warnings(StreamingTests)
    engine_apply_sanitizers(StreamingTests)
    add_test(NAME world-streaming COMMAND StreamingTests)
    set_tests_properties(world-streaming PROPERTIES LABELS "unit;streaming" TIMEOUT 120)
    add_executable(StreamingPolicyTests tests/streaming/StreamingPolicyTests.cpp)
    target_link_libraries(StreamingPolicyTests PRIVATE Engine)
    engine_apply_warnings(StreamingPolicyTests)
    engine_apply_sanitizers(StreamingPolicyTests)
    add_test(NAME streaming-policy COMMAND StreamingPolicyTests)
    set_tests_properties(streaming-policy PROPERTIES LABELS "unit;streaming" TIMEOUT 120)
endif()

if(ENGINE_ENABLE_INSTALL)
    install(FILES third_party/lua/LICENSE third_party/lua/README.md
        DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/GameEngine/third_party/lua)
    install(FILES third_party/recastnavigation/LICENSE.txt third_party/recastnavigation/README.md
        third_party/recastnavigation/proximity-grid-overflow.patch
        DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/GameEngine/third_party/recastnavigation)
endif()

if(ENGINE_BUILD_TESTS)
    add_executable(ScriptingTests tests/scripting/ScriptingTests.cpp)
    target_link_libraries(ScriptingTests PRIVATE Engine)
    target_compile_definitions(ScriptingTests PRIVATE SCRIPT_ASSET_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/tests/assets")
    engine_apply_warnings(ScriptingTests)
    engine_apply_sanitizers(ScriptingTests)
    add_test(NAME scripting COMMAND ScriptingTests)
    set_tests_properties(scripting PROPERTIES LABELS "unit;scripting" TIMEOUT 120)
endif()

if(ENGINE_BUILD_SANDBOX)
    # P25 OpenWorld sandbox: the simulation core is a library shared with the
    # headless traversal/soak tests.
    add_library(OpenWorldCore STATIC samples/OpenWorld/WorldLayout.cpp samples/OpenWorld/SandboxGame.cpp)
    target_include_directories(OpenWorldCore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/samples/OpenWorld)
    target_link_libraries(OpenWorldCore PUBLIC Engine)
    engine_apply_warnings(OpenWorldCore)
    engine_apply_sanitizers(OpenWorldCore)
    engine_apply_determinism(OpenWorldCore)
    if(ENGINE_BUILD_TESTS)
        add_executable(OpenWorldSandboxTests tests/openworld/SandboxTests.cpp)
        target_link_libraries(OpenWorldSandboxTests PRIVATE OpenWorldCore)
        engine_apply_warnings(OpenWorldSandboxTests)
        engine_apply_sanitizers(OpenWorldSandboxTests)
        engine_apply_determinism(OpenWorldSandboxTests)
        add_test(NAME openworld-traversal COMMAND OpenWorldSandboxTests)
        set_tests_properties(openworld-traversal PROPERTIES LABELS "unit;openworld;streaming;ai" TIMEOUT 1800)
    endif()
    add_executable(OpenWorld samples/OpenWorld/main.cpp)
    target_link_libraries(OpenWorld PRIVATE OpenWorldCore)
    engine_apply_warnings(OpenWorld)
    engine_apply_sanitizers(OpenWorld)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        set_target_properties(OpenWorld PROPERTIES BUILD_RPATH "$ORIGIN/lib")
    endif()
    if(ENGINE_STATIC_CXX_RUNTIME)
        target_link_options(OpenWorld PRIVATE -static-libstdc++ -static-libgcc)
    endif()
    add_custom_target(OpenWorldContent ALL
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_CURRENT_SOURCE_DIR}/samples/OpenWorld/assets
            $<TARGET_FILE_DIR:OpenWorld>/assets
        COMMENT "Syncing OpenWorld content")
    add_dependencies(OpenWorld OpenWorldContent)
    # P22 strict-budget streaming fly-through (renamed from OpenWorld in P25,
    # which now names the sandbox sample).
    add_executable(StreamingFlythrough samples/StreamingFlythrough/main.cpp)
    target_link_libraries(StreamingFlythrough PRIVATE Engine)
    engine_apply_warnings(StreamingFlythrough)
    engine_apply_sanitizers(StreamingFlythrough)
endif()

if(ENGINE_BUILD_TESTS)
    add_executable(StreamingImages tests/streaming/StreamingImages.cpp)
    target_link_libraries(StreamingImages PRIVATE Engine)
    target_compile_definitions(StreamingImages PRIVATE STREAM_ASSET_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/tests/assets")
    engine_apply_warnings(StreamingImages)
    engine_apply_sanitizers(StreamingImages)
    add_test(NAME streaming-images COMMAND StreamingImages)
    set_tests_properties(streaming-images PROPERTIES LABELS "graphics;streaming;jobs" TIMEOUT 180 SKIP_RETURN_CODE 77 WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
endif()

if(ENGINE_BUILD_TESTS)
    add_executable(MigrationContractTests tests/contracts/migrations/MigrationTests.cpp)
    target_link_libraries(MigrationContractTests PRIVATE Engine)
    target_compile_definitions(MigrationContractTests PRIVATE
        MIGRATION_FIXTURE_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/tests/contracts/migrations")
    engine_apply_warnings(MigrationContractTests)
    engine_apply_sanitizers(MigrationContractTests)
    add_test(NAME migration-contracts COMMAND MigrationContractTests)
    set_tests_properties(migration-contracts PROPERTIES
        LABELS "unit;contracts" TIMEOUT 60 WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
endif()

if(ENGINE_BUILD_TESTS)
    add_executable(JoltBarrierTests tests/jobs/JoltBarrierTests.cpp)
    target_link_libraries(JoltBarrierTests PRIVATE Jolt)
    # Jolt's public headers are external, including the reviewed backport.
    target_include_directories(JoltBarrierTests SYSTEM PRIVATE ${ENGINE_JOLT_COMPAT_INCLUDE} ${jolt_SOURCE_DIR})
    engine_apply_warnings(JoltBarrierTests)
    engine_apply_sanitizers(JoltBarrierTests)
    add_test(NAME jolt-completion-barrier COMMAND JoltBarrierTests)
    set_tests_properties(jolt-completion-barrier PROPERTIES LABELS "unit;jobs;physics3d" TIMEOUT 120)
endif()

if(ENGINE_BUILD_TESTS AND ENGINE_BUILD_SANDBOX AND Python3_Interpreter_FOUND)
    add_test(NAME streaming-flythrough COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/streaming/FlythroughTest.py
        $<TARGET_FILE:AssetCooker> $<TARGET_FILE:StreamingFlythrough>)
    set_tests_properties(streaming-flythrough PROPERTIES LABELS "graphics;streaming" TIMEOUT 300 SKIP_RETURN_CODE 77)
endif()

if(ENGINE_BUILD_TESTS)
    # Python contract tests for CI evidence and packaging helpers.
    if(NOT DEFINED Python3_Interpreter_FOUND)
        find_package(Python3 COMPONENTS Interpreter QUIET)
    endif()
    if(Python3_Interpreter_FOUND)
        add_test(NAME script-tests COMMAND ${Python3_EXECUTABLE} -m unittest discover
            -s ${CMAKE_CURRENT_SOURCE_DIR}/scripts -p "test_*.py")
        set_tests_properties(script-tests PROPERTIES
            LABELS "unit;docs" TIMEOUT 60 WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    endif()
endif()
if(ENGINE_ENABLE_INSTALL)
    install(TARGETS AssetCooker RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    install(FILES third_party/jolt/job-barrier-backport.patch
        DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/GameEngine/third_party/jolt)
endif()
