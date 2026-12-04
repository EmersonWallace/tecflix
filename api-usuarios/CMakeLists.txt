cmake_minimum_required(VERSION 3.20)
project(tecflix_users LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
option(TECFLIX_COVERAGE "Compilar con instrumentación de cobertura (gcov)" OFF)

add_subdirectory(../common common)

add_library(users_core
  src/file_lock.cpp
  src/page_file.cpp
  src/btree.cpp
  src/password_hasher.cpp
  src/user_repository.cpp
  src/users_routes.cpp)
target_include_directories(users_core PUBLIC src)
target_link_libraries(users_core PUBLIC tecflix_common)
target_compile_options(users_core PRIVATE -Wall -Wextra -Wpedantic)

add_executable(api_usuarios src/main.cpp)
target_link_libraries(api_usuarios PRIVATE users_core)

option(TECFLIX_BENCH "Compilar los microbenchmarks" OFF)
if(TECFLIX_BENCH)
  add_executable(btree_bench bench/btree_bench.cpp)
  target_link_libraries(btree_bench PRIVATE users_core)
endif()

enable_testing()
add_executable(users_tests tests/btree_test.cpp tests/user_repository_test.cpp tests/routes_test.cpp tests/password_hasher_test.cpp tests/multi_instance_test.cpp)
target_link_libraries(users_tests PRIVATE users_core Catch2::Catch2WithMain)
add_test(NAME users_tests COMMAND users_tests)

if(TECFLIX_COVERAGE)
  foreach(target users_core users_tests api_usuarios)
    target_compile_options(${target} PRIVATE --coverage -O0)
    target_link_options(${target} PRIVATE --coverage)
  endforeach()
endif()
