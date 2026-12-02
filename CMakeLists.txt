cmake_minimum_required(VERSION 3.20)

# miniz 3.1.2 declares a bare cmake_minimum_required(VERSION 3.5).
# CMake 4 refuses that unless this policy floor is set, and CMake >= 3.31
# deprecates anything below 3.10. Lexbor and pugixml use min...max ranges and
# are unaffected.
set(CMAKE_POLICY_VERSION_MINIMUM 3.10 CACHE STRING "" FORCE)

# GCC is the canonical toolchain. A caller can still override the compiler
# explicitly for fuzzing or experiments; the preset files inherit this default.
if(NOT DEFINED CMAKE_C_COMPILER)
  find_program(CMAKE_C_COMPILER NAMES gcc REQUIRED)
endif()
if(NOT DEFINED CMAKE_CXX_COMPILER)
  find_program(CMAKE_CXX_COMPILER NAMES g++ REQUIRED)
endif()

# manifest.json is the single source of truth for the version. The Python
# build front end reads the same file.
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/manifest.json" CE_MANIFEST_JSON)
string(JSON CE_MANIFEST_VERSION GET "${CE_MANIFEST_JSON}" version)

project(calibreEngine VERSION ${CE_MANIFEST_VERSION} LANGUAGES C CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# The measured GCC release configuration: O3 comes from CMake, plus LTO and
# -fno-plt. The preset sets the same; keep plain `cmake -S . -B build` in line.
if(CMAKE_BUILD_TYPE STREQUAL "Release" AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  if(NOT DEFINED CMAKE_INTERPROCEDURAL_OPTIMIZATION)
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION ON)
  endif()
  add_compile_options(-fno-plt)
endif()

configure_file(
  ${CMAKE_CURRENT_SOURCE_DIR}/cmake/ce_version_generated.hpp.in
  ${CMAKE_CURRENT_BINARY_DIR}/generated/ce/version_generated.hpp
  @ONLY
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

option(CE_BUILD_TESTS "Build unit tests" ON)
option(CE_BUILD_FUZZERS "Build libFuzzer targets (Clang only)" OFF)
option(CE_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

# GCC is the supported toolchain. libFuzzer is the one exception; it requires
# Clang and is enabled explicitly with CE_BUILD_FUZZERS=ON.
if(NOT CE_BUILD_FUZZERS AND (NOT CMAKE_C_COMPILER_ID STREQUAL "GNU" OR NOT CMAKE_CXX_COMPILER_ID STREQUAL "GNU"))
  message(FATAL_ERROR "calibreEngine builds with GCC (gcc/g++). For libFuzzer, pass -DCE_BUILD_FUZZERS=ON and Clang paths explicitly.")
endif()

# Third-party. Keep these pinned in third_party/README.md.
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(INSTALL_PROJECT OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/miniz EXCLUDE_FROM_ALL)

# miniz's zlib-compatible aliases lose `inline` under -std=c++17
# (__STRICT_ANSI__), so every TU that includes <miniz.h> without using them
# trips -Wunused-function. calibreEngine uses only the mz_* API. Upstream
# fixed MZ_FORCEINLINE after 3.1.2; this definition stays valid either way.
target_compile_definitions(miniz INTERFACE MINIZ_NO_ZLIB_COMPATIBLE_NAMES)

set(PUGIXML_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(PUGIXML_INSTALL OFF CACHE BOOL "" FORCE)
set(PUGIXML_NO_EXCEPTIONS OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/pugixml EXCLUDE_FROM_ALL)

set(LEXBOR_BUILD_SHARED OFF CACHE BOOL "" FORCE)
set(LEXBOR_BUILD_STATIC ON CACHE BOOL "" FORCE)
set(LEXBOR_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(LEXBOR_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(LEXBOR_BUILD_UTILS OFF CACHE BOOL "" FORCE)
set(LEXBOR_BUILD_BENCHMARKS OFF CACHE BOOL "" FORCE)
set(LEXBOR_INSTALL_HEADERS OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/lexbor EXCLUDE_FROM_ALL)

# zlib-ng supplies raw DEFLATE compression, inflate and hardware-accelerated
# CRC-32. ZIP container parsing and writing stay with miniz. Keep the
# zlib-compatible symbol names off so only the zng_* API is linked, and skip
# gzFile, tests, fuzzers and benchmarks.
set(BUILD_TESTING OFF)
set(WITH_GTEST OFF CACHE BOOL "" FORCE)
set(WITH_FUZZERS OFF CACHE BOOL "" FORCE)
set(WITH_BENCHMARKS OFF CACHE BOOL "" FORCE)
set(WITH_BENCHMARK_APPS OFF CACHE BOOL "" FORCE)
set(WITH_GZFILEOP OFF CACHE BOOL "" FORCE)
set(ZLIB_COMPAT OFF CACHE BOOL "" FORCE)
set(ZLIB_ALIASES OFF CACHE BOOL "" FORCE)
set(WITH_NATIVE_INSTRUCTIONS OFF CACHE BOOL "" FORCE)
set(WITH_RUNTIME_CPU_DETECTION ON CACHE BOOL "" FORCE)
add_subdirectory(third_party/zlib-ng EXCLUDE_FROM_ALL)
unset(BUILD_TESTING)

if(CE_BUILD_TESTS)
  set(CATCH_INSTALL_DOCS OFF CACHE BOOL "" FORCE)
  set(CATCH_INSTALL_EXTRAS OFF CACHE BOOL "" FORCE)
  add_subdirectory(third_party/catch2 EXCLUDE_FROM_ALL)
endif()

add_library(ce_core STATIC
  src/core/crc32.cpp
  src/core/deflate.cpp
  src/core/error.cpp
  src/core/log.cpp
  src/core/options.cpp
  src/core/url.cpp
  src/core/zip.cpp
  src/core/xml.cpp
  src/core/html.cpp
  src/core/css.cpp
  src/core/encoding.cpp
  src/formats/epub.cpp
  src/output/markdown.cpp
  src/output/layout.cpp
  src/output/table.cpp
  src/output/txtz.cpp
)

target_include_directories(ce_core PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_BINARY_DIR}/generated
)

# Internal implementation headers (core/deflate.hpp) are not installed.
target_include_directories(ce_core PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)

# lexbor's C headers reuse type and function names; GCC's -Wshadow reports
# that as "hides constructor" in C++. Scope warnings to our own code.
target_include_directories(ce_core SYSTEM PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/lexbor/source
)

target_link_libraries(ce_core PUBLIC miniz pugixml PRIVATE lexbor_static zlib-ng)

target_compile_options(ce_core PRIVATE
  -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion
)

if(CE_WARNINGS_AS_ERRORS)
  target_compile_options(ce_core PRIVATE -Werror)
endif()

add_executable(ce-convert src/cli/main.cpp)
target_link_libraries(ce-convert PRIVATE ce_core)
target_compile_options(ce-convert PRIVATE -Wall -Wextra -Wpedantic)

if(CE_WARNINGS_AS_ERRORS)
  target_compile_options(ce-convert PRIVATE -Werror)
endif()

install(TARGETS ce-convert RUNTIME DESTINATION bin)

if(CE_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

if(CE_BUILD_FUZZERS)
  if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    message(FATAL_ERROR "CE_BUILD_FUZZERS requires Clang")
  endif()
  foreach(target fuzz_html fuzz_epub fuzz_deflate)
    add_executable(${target} tests/fuzz/${target}.cpp)
    target_link_libraries(${target} PRIVATE ce_core)
    target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_compile_options(${target} PRIVATE -fsanitize=fuzzer,address,undefined -fno-omit-frame-pointer)
    target_link_options(${target} PRIVATE -fsanitize=fuzzer,address,undefined)
  endforeach()
endif()
