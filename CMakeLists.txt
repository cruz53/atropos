cmake_minimum_required(VERSION 3.21)
project(atropos LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_compile_options(-Wall -Wextra -Wpedantic -Wshadow)

# On Windows, put the C++ library inside the programs so they run without its DLL.
if(MINGW)
  add_link_options(-static)
endif()

# The front end is a library so the command-line tool and the tests share it.
add_library(atropos_frontend STATIC
  compiler/src/ast_json.cpp
  compiler/src/catalog.cpp
  compiler/src/check.cpp
  compiler/src/diagnostic.cpp
  compiler/src/frontend.cpp
  compiler/src/lexer.cpp
  compiler/src/parser.cpp
  compiler/src/symbols.cpp
  compiler/src/types.cpp
)
target_include_directories(atropos_frontend PUBLIC compiler/src)

add_executable(atroposc compiler/src/main.cpp)
target_link_libraries(atroposc PRIVATE atropos_frontend)

enable_testing()
add_executable(atropos_tests tests/test_main.cpp)
target_link_libraries(atropos_tests PRIVATE atropos_frontend)
add_test(NAME frontend COMMAND atropos_tests ${CMAKE_CURRENT_SOURCE_DIR}/tests)
