cmake_minimum_required(VERSION 3.20)

# Lexbor and pugixml still declare compatibility with CMake < 3.5.
# CMake 4 refuses that unless this policy floor is set.
set(CMAKE_POLICY_VERSION_MINIMUM 3.5 CACHE STRING "" FORCE)

project(calibreEngine VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

option(CE_BUILD_TESTS "Build unit tests" ON)
option(CE_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

# Third-party. Keep these pinned in third_party/README.md.
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(INSTALL_PROJECT OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/miniz EXCLUDE_FROM_ALL)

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

if(CE_BUILD_TESTS)
  set(CATCH_INSTALL_DOCS OFF CACHE BOOL "" FORCE)
  set(CATCH_INSTALL_EXTRAS OFF CACHE BOOL "" FORCE)
  add_subdirectory(third_party/catch2 EXCLUDE_FROM_ALL)
endif()

add_library(ce_core STATIC
  src/core/error.cpp
  src/core/log.cpp
  src/core/options.cpp
  src/core/url.cpp
  src/core/zip.cpp
  src/core/xml.cpp
  src/core/html.cpp
  src/core/css.cpp
  src/formats/epub.cpp
  src/output/markdown.cpp
  src/output/txtz.cpp
)

target_include_directories(ce_core PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_link_libraries(ce_core PUBLIC miniz pugixml PRIVATE lexbor_static)

target_compile_options(ce_core PRIVATE
  -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion
)

if(CE_WARNINGS_AS_ERRORS)
  target_compile_options(ce_core PRIVATE -Werror)
endif()

add_executable(ce-convert src/cli/main.cpp)
target_link_libraries(ce-convert PRIVATE ce_core)
target_compile_options(ce-convert PRIVATE -Wall -Wextra -Wpedantic)

install(TARGETS ce-convert RUNTIME DESTINATION bin)

if(CE_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
