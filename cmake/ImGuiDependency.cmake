# P19: Dear ImGui for the optional developer tools (ENGINE_BUILD_DEVUI).
# Same policy as Jolt: an unmodified full-commit archive verified by SHA256.
# Only the DevUI target links it; the Engine library and installed package
# never do. Offline: -DFETCHCONTENT_SOURCE_DIR_IMGUI=/path/to/imgui-source.
include(FetchContent)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
FetchContent_Declare(imgui
    URL https://codeload.github.com/ocornut/imgui/tar.gz/f5befd2d29e66809cd1110a152e375a7f1981f06
    URL_HASH SHA256=85f4ce357df05bcc331b587f01976f47fb55f19fadf477a7907289686bc3f4c8)
# Upstream has no CMakeLists.txt; MakeAvailable only populates the source.
FetchContent_MakeAvailable(imgui)

add_library(imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp)
target_include_directories(imgui SYSTEM PUBLIC ${imgui_SOURCE_DIR})
# 32-bit indices keep large inspector/log windows in one draw list, and the
# renderer uploads them straight into an engine IndexBuffer.
target_compile_definitions(imgui PUBLIC
    "ImDrawIdx=unsigned int"
    IMGUI_DISABLE_OBSOLETE_FUNCTIONS
    IMGUI_DISABLE_DEFAULT_SHELL_FUNCTIONS)
target_compile_features(imgui PUBLIC cxx_std_17)
set_target_properties(imgui PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(ENGINE_ENABLE_SANITIZERS)
    target_compile_options(imgui PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
endif()
if(ENGINE_ENABLE_TSAN)
    target_compile_options(imgui PRIVATE -fsanitize=thread -fno-omit-frame-pointer)
endif()
