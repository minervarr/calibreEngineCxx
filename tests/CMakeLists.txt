add_executable(ce_tests
  unit/test_smoke.cpp
  unit/test_url.cpp
  unit/test_epub.cpp
  unit/test_css.cpp
  unit/test_options.cpp
)

target_link_libraries(ce_tests PRIVATE ce_core Catch2::Catch2WithMain)
target_include_directories(ce_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../include)
target_compile_options(ce_tests PRIVATE -Wall -Wextra -Wpedantic)

include(Catch)
catch_discover_tests(ce_tests)
