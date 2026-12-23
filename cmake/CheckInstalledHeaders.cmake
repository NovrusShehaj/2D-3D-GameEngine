# P03: verify that no test-only seam escaped into the installed public
# headers. Run after `cmake --install`:
#
#   cmake -DINSTALL_PREFIX=<stage> -P cmake/CheckInstalledHeaders.cmake
#
# A guard that cannot fire is worse than no guard: it reports success while
# proving nothing. Two silent-pass modes are handled here.
#
#   1. Stale names. Every forbidden symbol must exist somewhere in the source
#      tree, so a rename cannot quietly neuter this list. Earlier revisions
#      named "InitForTesting", which has never existed in this codebase, so the
#      check passed while being unable to detect any leak.
#   2. Empty scan. A glob that matches zero headers would otherwise "pass"
#      trivially, so that case fails loudly instead.

if(NOT DEFINED INSTALL_PREFIX)
    message(FATAL_ERROR "INSTALL_PREFIX is required")
endif()

set(include_dir "${INSTALL_PREFIX}/include")
if(NOT IS_DIRECTORY "${include_dir}")
    message(FATAL_ERROR "Installed include directory not found: ${include_dir}")
endif()

file(GLOB_RECURSE installed_headers "${include_dir}/*.hpp")
list(LENGTH installed_headers header_count)
if(header_count EQUAL 0)
    message(FATAL_ERROR
        "No installed headers found under ${include_dir}: the seam check would "
        "prove nothing, so it fails instead of passing vacuously.")
endif()

# Forbidden test-only symbols. Every entry must be a real name in this tree, so
# the self-check below cannot be satisfied by a name that never existed:
#   InitMemoryForTesting, SetBackingFailureCountdown,
#   ResetBackingFailureCountdown, FailNextAtomicWrite, ResetAtomicWriteFailure
#     declared in src/Engine/Testing/TestSeams.hpp, defined in
#     src/Engine/Testing/TestSeams.cpp, used by src/Engine/Tests/*.cpp
#   s_ActiveInputSystem
#     test-target state in src/Engine/Input/InputSystem.cpp
#
# The previous list named "InitForTesting", which has never existed in this
# codebase, and "backingFailureCountdown", which is a documentation concept
# rather than a symbol (it appears only under docs/ and .agents/). Neither could
# ever match, so the check reported success while detecting nothing.
set(forbidden_symbols
    "InitMemoryForTesting"
    "SetBackingFailureCountdown"
    "ResetBackingFailureCountdown"
    "FailNextAtomicWrite"
    "ResetAtomicWriteFailure"
    "s_ActiveInputSystem")

# Verify each forbidden symbol actually exists in the source tree. Without this,
# renaming a seam silently disarms the check. Every source file is read once.
if(DEFINED SOURCE_DIR)
    set(seam_root "${SOURCE_DIR}")
else()
    # Default: the checkout that owns this script (cmake/ lives at the root).
    get_filename_component(seam_root "${CMAKE_CURRENT_LIST_DIR}/.." REALPATH)
endif()

file(GLOB_RECURSE seam_sources "${seam_root}/src/*.hpp" "${seam_root}/src/*.cpp")
if(NOT seam_sources)
    message(FATAL_ERROR
        "No sources found under ${seam_root}/src: the seam self-check cannot "
        "confirm that its forbidden symbols are real, so it fails.")
endif()

set(seam_corpus "")
foreach(source IN LISTS seam_sources)
    file(READ "${source}" source_contents)
    string(APPEND seam_corpus "${source_contents}")
endforeach()

set(unverifiable "")
foreach(symbol IN LISTS forbidden_symbols)
    string(FIND "${seam_corpus}" "${symbol}" seam_position)
    if(seam_position EQUAL -1)
        list(APPEND unverifiable "${symbol}")
    endif()
endforeach()

if(unverifiable)
    string(REPLACE ";" ", " names "${unverifiable}")
    if(ALLOW_UNVERIFIABLE_SEAM_SYMBOLS)
        set(allowed_unverifiable "${names}")
    else()
        message(FATAL_ERROR
            "Forbidden symbols [${names}] were not found anywhere in the source "
            "tree, so this check could not possibly detect them. Either rename the "
            "entry to a symbol that exists, or, once you have confirmed the symbol "
            "is genuinely gone from the codebase, pass "
            "-DALLOW_UNVERIFIABLE_SEAM_SYMBOLS=ON to retire the entry.")
    endif()
endif()

# Scan the installed tree for any of the forbidden symbols.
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

list(LENGTH forbidden_symbols forbidden_count)
if(DEFINED allowed_unverifiable)
    message(STATUS
        "Installed-header seam check passed: ${header_count} headers scanned, "
        "source self-check skipped for [${allowed_unverifiable}] by "
        "ALLOW_UNVERIFIABLE_SEAM_SYMBOLS.")
else()
    message(STATUS
        "Installed-header seam check passed: ${header_count} headers scanned, "
        "${forbidden_count} forbidden symbols verified present in source.")
endif()
