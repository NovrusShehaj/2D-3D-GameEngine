# P21: unmodified Lua 5.5.1 VM, privately compiled as C++ for safe unwinding.
set(lua_dir "${CMAKE_CURRENT_SOURCE_DIR}/third_party/lua/src")
set(lua_units lapi lauxlib lbaselib lcode lctype ldebug ldo ldump lfunc lgc
    llex lmathlib lmem lobject lopcodes lparser lstate lstring lstrlib
    ltable ltablib ltm lundump lutf8lib lvm lzio)
set(lua_sources "")
foreach(unit IN LISTS lua_units)
    list(APPEND lua_sources "${lua_dir}/${unit}.c")
endforeach()
set_source_files_properties(${lua_sources} PROPERTIES LANGUAGE CXX)
add_library(lua_vm OBJECT ${lua_sources})
target_include_directories(lua_vm SYSTEM PRIVATE "${lua_dir}")
set_target_properties(lua_vm PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(ENGINE_ENABLE_SANITIZERS)
    target_compile_options(lua_vm PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
endif()
if(ENGINE_ENABLE_TSAN)
    target_compile_options(lua_vm PRIVATE -fsanitize=thread -fno-omit-frame-pointer)
endif()
