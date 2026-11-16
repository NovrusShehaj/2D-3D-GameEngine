# P03: verify that no test-only seam escaped into the installed public
# headers. Run after `cmake --install`:
#
#   cmake -DINSTALL_PREFIX=<stage> -P cmake/CheckInstalledHeaders.cmake

if(NOT DEFINED INSTALL_PREFIX)
    message(FATAL_ERROR "INSTALL_PREFIX is required")
endif()

set(include_dir "${INSTALL_PREFIX}/include")
if(NOT IS_DIRECTORY "${include_dir}")
    message(FATAL_ERROR "Installed include directory not found: ${include_dir}")
endif()

file(GLOB_RECURSE installed_headers "${include_dir}/*.hpp")
set(forbidden_symbols
    "InitForTesting"
    "s_ActiveInputSystem"
    "backingFailureCountdown")

set(found "")
foreach(header IN LISTS installed_headers)
    file(READ "${header}" contents)
    foreach(symbol IN LISTS forbidden_symbols)
        string(FIND "${contents}" "${symbol}" position)
        if(NOT position EQUAL -1)
            file(RELATIVE_PATH relative "${INSTALL_PREFIX}" "${header}")
            list(APPEND found "${relative}: ${symbol}")
        endif()
    endforeach()
endforeach()

if(found)
    string(REPLACE ";" "\n  " details "${found}")
    message(FATAL_ERROR
        "Test-only symbols found in installed headers:\n  ${details}")
endif()

list(LENGTH installed_headers header_count)
message(STATUS
    "Installed-header seam check passed (${header_count} headers, no test-only symbols).")
