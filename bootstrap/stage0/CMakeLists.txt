# SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.25)
project(hinac0 VERSION 0.1.0 LANGUAGES CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_library(stage0_lib STATIC
  src/diag.cpp
  src/lexer.cpp
  src/parser.cpp
  src/sema.cpp
  src/codegen.cpp
  src/driver.cpp
)

target_include_directories(stage0_lib PUBLIC src)

add_executable(hinac0
  src/main.cpp
)
target_link_libraries(hinac0 PRIVATE stage0_lib)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(stage0_lib PRIVATE -Wall -Wextra -Wpedantic -Werror)
  target_compile_options(hinac0 PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

enable_testing()

add_executable(stage0_tests
  tests/test_main.cpp
  tests/diag_test.cpp
  tests/lexer_test.cpp
  tests/parser_test.cpp
  tests/sema_test.cpp
  tests/codegen_test.cpp
  tests/driver_e2e_test.cpp
)
target_link_libraries(stage0_tests PRIVATE stage0_lib)
target_include_directories(stage0_tests PRIVATE tests)
target_compile_definitions(stage0_tests PRIVATE
  STAGE0_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
  HINAC0_BIN="$<TARGET_FILE:hinac0>"
)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(stage0_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

add_test(NAME stage0_unit COMMAND stage0_tests)
set_tests_properties(stage0_unit PROPERTIES ENVIRONMENT "STAGE0_SOURCE_DIR=${CMAKE_SOURCE_DIR}")

add_test(NAME cli_version COMMAND hinac0 --version)
set_tests_properties(cli_version PROPERTIES PASS_REGULAR_EXPRESSION "^hinac0 0\\.1\\.0-stage0\n?$")
