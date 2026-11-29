cmake_minimum_required(VERSION 3.20)
project(tecflix_streaming LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
option(TECFLIX_COVERAGE "Compilar con instrumentación de cobertura (gcov)" OFF)

add_subdirectory(../common common)

add_library(streaming_core
  src/ladder_planner.cpp
  src/ffmpeg_arguments.cpp
  src/process_runner.cpp
  src/transcode_limiter.cpp
  src/transcoder.cpp
  src/connection_pool.cpp
  src/access_guard.cpp
  src/streaming_routes.cpp)
target_include_directories(streaming_core PUBLIC src)
target_link_libraries(streaming_core PUBLIC tecflix_common)
target_compile_options(streaming_core PRIVATE -Wall -Wextra -Wpedantic)

add_executable(api_streaming src/main.cpp)
target_link_libraries(api_streaming PRIVATE streaming_core)

enable_testing()
add_executable(streaming_tests tests/streaming_test.cpp tests/routes_test.cpp tests/transcode_limiter_test.cpp)
target_link_libraries(streaming_tests PRIVATE streaming_core Catch2::Catch2WithMain)
add_test(NAME streaming_tests COMMAND streaming_tests)

if(TECFLIX_COVERAGE)
  foreach(target streaming_core streaming_tests api_streaming)
    target_compile_options(${target} PRIVATE --coverage -O0)
    target_link_options(${target} PRIVATE --coverage)
  endforeach()
endif()
