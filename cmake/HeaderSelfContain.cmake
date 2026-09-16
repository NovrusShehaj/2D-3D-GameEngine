# TEST-001/BUILD-001: verify every public header compiles as the first include
# in a standalone translation unit (no reliance on include order).
#
# Invoked by the public-headers-self-contained CTest entry:
#   cmake -DCXX_COMPILER=<compiler> -DINCLUDE_DIRS=<dir>[;<dir>...] -P <this file>

set(HEADERS
    Engine/Core/Application.hpp
    Engine/Input/InputSystem.hpp
    Engine/Input/Keyboard.hpp
    Engine/Input/Mouse.hpp
    Engine/Input/Gamepad.hpp
    Engine/Memory/Allocator.hpp
    Engine/Memory/LinearAllocator.hpp
    Engine/Memory/Memory.hpp
    Engine/Memory/PoolAllocator.hpp
)

set(FAILED "")
foreach(header ${HEADERS})
    set(src_file "${CMAKE_CURRENT_BINARY_DIR}/header_check_${header}.cpp")
    string(REPLACE "/" "_" safe_name "header_check_${header}")
    set(src_file "${CMAKE_CURRENT_BINARY_DIR}/${safe_name}.cpp")
    file(WRITE "${src_file}" "#include \"${header}\"\nint main() { return 0; }\n")
    set(obj_file "${CMAKE_CURRENT_BINARY_DIR}/${safe_name}.o")
    set(include_flags "")
    foreach(dir ${INCLUDE_DIRS})
        list(APPEND include_flags "-I${dir}")
    endforeach()
    execute_process(
        COMMAND "${CXX_COMPILER}" -std=c++${STDLIB} -fsyntax-only ${include_flags} "${src_file}"
        RESULT_VARIABLE rc
        OUTPUT_VARIABLE out
        ERROR_VARIABLE err)
    if(NOT rc EQUAL 0)
        message(STATUS "Header NOT self-contained: ${header}\n${err}")
        list(APPEND FAILED "${header}")
    endif()
endforeach()

if(FAILED)
    message(FATAL_ERROR "Public headers failed standalone compilation: ${FAILED}")
endif()
message(STATUS "All ${HEADERS} public headers compile standalone.")
