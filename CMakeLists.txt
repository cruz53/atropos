cmake_minimum_required(VERSION 3.21)
project(atropos LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(ATROPOS_BUILD_GUI "Build the development environment (downloads wxWidgets)" OFF)

# Linked by our own targets only, so libraries we use are not held to these.
add_library(atropos_warnings INTERFACE)
target_compile_options(atropos_warnings INTERFACE -Wall -Wextra -Wpedantic -Wshadow)

# On Windows, put the C++ library inside the programs so they run without its DLL.
if(MINGW)
  add_link_options(-static)
endif()

# The front end is a library so the command-line tool and the tests share it.
add_library(atropos_frontend STATIC
  compiler/src/ast_json.cpp
  compiler/src/catalog.cpp
  compiler/src/check.cpp
  compiler/src/check_fbd.cpp
  compiler/src/check_ladder.cpp
  compiler/src/check_sfc.cpp
  compiler/src/check_st.cpp
  compiler/src/diagnostic.cpp
  compiler/src/frontend.cpp
  compiler/src/functions.cpp
  compiler/src/hardware.cpp
  compiler/src/hardware_parser.cpp
  compiler/src/lexer.cpp
  compiler/src/parser.cpp
  compiler/src/parser_fbd.cpp
  compiler/src/parser_sfc.cpp
  compiler/src/parser_st.cpp
  compiler/src/modules.cpp
  compiler/src/project.cpp
  compiler/src/semantics.cpp
  compiler/src/settings.cpp
  compiler/src/symbols.cpp
  compiler/src/types.cpp
)
target_include_directories(atropos_frontend PUBLIC compiler/src)
target_link_libraries(atropos_frontend PRIVATE atropos_warnings)

# Works out the drawings, and describes every command. It has no GUI dependency.
add_library(atropos_view STATIC
  view/src/commands.cpp
  view/src/draw_fbd.cpp
  view/src/draw_ladder.cpp
  view/src/draw_sfc.cpp
  view/src/drop.cpp
  view/src/layout.cpp
  view/src/picture.cpp
)
target_include_directories(atropos_view PUBLIC view/src)
target_link_libraries(atropos_view PUBLIC atropos_frontend PRIVATE atropos_warnings)

# Runs programs: turns them into a common form, and simulates it. The runtime headers are
# the same ones that will be built into programs for real controllers.
add_library(atropos_engine STATIC
  engine/src/lower.cpp
  engine/src/machine.cpp
  engine/src/simulation.cpp
)
target_include_directories(atropos_engine PUBLIC engine/src runtime)
target_link_libraries(atropos_engine PUBLIC atropos_frontend PRIVATE atropos_warnings)

add_executable(atroposc compiler/src/main.cpp)
target_link_libraries(atroposc PRIVATE atropos_frontend atropos_warnings)

enable_testing()
add_executable(atropos_tests tests/test_main.cpp tests/test_simulation.cpp)
target_link_libraries(atropos_tests PRIVATE atropos_view atropos_engine atropos_warnings)
add_test(NAME frontend COMMAND atropos_tests ${CMAKE_CURRENT_SOURCE_DIR}/tests)

if(ATROPOS_BUILD_GUI)
  add_subdirectory(gui)
endif()
