cmake_minimum_required(VERSION 3.10)
project(lattice_sim CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

add_executable(lattice_sim
  src/main.cpp
  src/shapes.cpp        # start and target shapes
  src/groups.cpp        # several groups on the floor at once
  src/simulator.cpp     # the engine: state, rules, clock; checks plans
  src/algorithms.cpp    # the table of algorithms
  src/planner.cpp       # the first algorithm: SurfacePlanner
  src/io.cpp            # files of a run
  src/not_public.cpp    # stand-ins for the parts that are not public
  src/view.cpp)         # the interactive viewer page (viewer/viewer.html, built in through src/viewer_html.hpp)

if(NOT MSVC)
  target_compile_options(lattice_sim PRIVATE -Wall -Wextra)
endif()

enable_testing()
add_test(NAME shapes_and_rules COMMAND python3 ${CMAKE_SOURCE_DIR}/tools/run_tests.py --bin $<TARGET_FILE:lattice_sim> --quick)
