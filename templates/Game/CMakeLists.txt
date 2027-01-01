cmake_minimum_required(VERSION 3.21)
project(ExternalGame VERSION 0.1.0 LANGUAGES CXX)

set(GAME_MODE "simulation" CACHE STRING "simulation, 2d, or 3d")
set_property(CACHE GAME_MODE PROPERTY STRINGS simulation 2d 3d)
if(GAME_MODE STREQUAL "simulation")
    set(component Simulation)
    set(source simulation.cpp)
elseif(GAME_MODE STREQUAL "2d")
    set(component Engine)
    set(source game2d.cpp)
elseif(GAME_MODE STREQUAL "3d")
    set(component Engine)
    set(source game3d.cpp)
else()
    message(FATAL_ERROR "GAME_MODE must be simulation, 2d, or 3d")
endif()
# Installed SDK only, never add_subdirectory or a source-tree include path.
find_package(GameEngine 0.1 REQUIRED COMPONENTS ${component})
add_executable(ExternalGame src/main.cpp src/${source})
target_compile_features(ExternalGame PRIVATE cxx_std_17)
target_link_libraries(ExternalGame PRIVATE GameEngine::${component})
set_target_properties(ExternalGame PROPERTIES CXX_EXTENSIONS OFF
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/run/$<CONFIG>")
if(SDK_TEST_IMPORT_CHECK)
    include("${SDK_TEST_IMPORT_CHECK}")
    require_sdk_target(GameEngine::${component})
endif()

# Explicit asset list: adding a required file requires declaring it here.
# Never glob the project tree into a release archive.
set(required_assets title.txt)
foreach(asset IN LISTS required_assets)
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/assets/${asset}")
        message(FATAL_ERROR "Required game asset is missing: assets/${asset}")
    endif()
endforeach()
add_custom_target(GameAssets ALL
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:ExternalGame>/assets"
    VERBATIM)
foreach(asset IN LISTS required_assets)
    add_custom_command(TARGET GameAssets POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
          "${CMAKE_CURRENT_SOURCE_DIR}/assets/${asset}" "$<TARGET_FILE_DIR:ExternalGame>/assets/${asset}"
        VERBATIM)
    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/assets/${asset}" DESTINATION bin/assets)
endforeach()
add_dependencies(ExternalGame GameAssets)

# Optional procedural terrain cook, deliberately off for the starter examples.
# An installed desktop SDK supplies AssetCooker; no engine checkout needed.
set(GAME_ASSET_COOKER "" CACHE FILEPATH "Optional installed AssetCooker executable")
if(GAME_ASSET_COOKER)
    if(NOT EXISTS "${GAME_ASSET_COOKER}")
        message(FATAL_ERROR "GAME_ASSET_COOKER does not exist")
    endif()
    set(world "${CMAKE_CURRENT_BINARY_DIR}/cooked/world.pack")
    add_custom_command(OUTPUT "${world}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/cooked"
        COMMAND "${GAME_ASSET_COOKER}" --terrain-grid "${world}" 2 2
        DEPENDS "${GAME_ASSET_COOKER}" VERBATIM)
    add_custom_target(GameCookedAssets ALL DEPENDS "${world}")
    add_dependencies(ExternalGame GameCookedAssets)
    install(FILES "${world}" DESTINATION bin/assets)
endif()

# Package the SDK's supplied notices. Override for nonstandard SDK layouts.
set(GAMEENGINE_NOTICES_DIR "${GameEngine_DIR}/../../../share/doc/GameEngine"
    CACHE PATH "Directory containing the installed GameEngine notices")
foreach(notice LICENSE THIRD_PARTY.md)
    if(NOT EXISTS "${GAMEENGINE_NOTICES_DIR}/${notice}")
        message(FATAL_ERROR "Installed SDK notice missing: ${notice}; set GAMEENGINE_NOTICES_DIR")
    endif()
endforeach()
install(TARGETS ExternalGame RUNTIME DESTINATION bin)
install(DIRECTORY "${GAMEENGINE_NOTICES_DIR}/" DESTINATION notices/GameEngine)
# A Windows desktop build may need GLFW and other app-local DLLs. Include
# CMake-known DLLs and explicitly supplied redistributable dependencies.
set(GAME_RUNTIME_FILES "" CACHE STRING "Additional redistributable runtime files")
if(WIN32)
    install(FILES $<TARGET_RUNTIME_DLLS:ExternalGame> DESTINATION bin)
    # vcpkg may copy an app-local GLFW DLL even when its imported target has
    # no runtime location exposed to TARGET_RUNTIME_DLLS.
    if(NOT component STREQUAL "Simulation")
        install(FILES "$<TARGET_FILE_DIR:ExternalGame>/glfw3.dll" DESTINATION bin OPTIONAL)
    endif()
endif()
if(GAME_RUNTIME_FILES)
    install(FILES ${GAME_RUNTIME_FILES} DESTINATION bin)
endif()
include(CTest)
if(BUILD_TESTING)
    add_test(NAME asset-check COMMAND ExternalGame --check-assets)
    if(GAME_MODE STREQUAL "simulation")
        add_test(NAME fixed-ticks COMMAND ExternalGame)
    endif()
endif()
set(CPACK_GENERATOR ZIP)
set(CPACK_PACKAGE_FILE_NAME "ExternalGame-${GAME_MODE}-${PROJECT_VERSION}")
include(CPack)
