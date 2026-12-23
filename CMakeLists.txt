cmake_minimum_required(VERSION 3.16)
project(phys_guardrail VERSION 0.1.0 LANGUAGES CXX)

option(PHYS_GUARDRAIL_BUILD_TESTS "Build unit tests and fuzz suite" ON)
option(PHYS_GUARDRAIL_BUILD_BENCH "Build zero-allocation microbenchmark" ON)

add_library(phys_guardrail INTERFACE)
add_library(phys_guardrail::phys_guardrail ALIAS phys_guardrail)

target_compile_features(phys_guardrail INTERFACE cxx_std_17)
target_include_directories(
  phys_guardrail
  INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)

if(PHYS_GUARDRAIL_BUILD_TESTS)
  enable_testing()
  add_executable(test_guardrail tests/test_guardrail.cpp)
  target_link_libraries(test_guardrail PRIVATE phys_guardrail::phys_guardrail)
  target_compile_options(test_guardrail PRIVATE -O3 -Wall -Wextra -Werror)
  add_test(NAME test_guardrail COMMAND test_guardrail)

  add_executable(test_guardrail_scalar tests/test_guardrail.cpp)
  target_link_libraries(test_guardrail_scalar PRIVATE phys_guardrail::phys_guardrail)
  target_compile_definitions(test_guardrail_scalar PRIVATE PHYS_GUARDRAIL_FORCE_SCALAR=1)
  target_compile_options(test_guardrail_scalar PRIVATE -O3 -Wall -Wextra -Werror)
  add_test(NAME test_guardrail_scalar COMMAND test_guardrail_scalar)
endif()

if(PHYS_GUARDRAIL_BUILD_BENCH)
  add_executable(bench_guardrail benchmarks/bench_guardrail.cpp)
  target_link_libraries(bench_guardrail PRIVATE phys_guardrail::phys_guardrail)
  target_compile_options(bench_guardrail PRIVATE -O3 -Wall -Wextra -Werror)
endif()

include(GNUInstallDirs)
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(TARGETS phys_guardrail EXPORT phys_guardrailTargets)
install(
  EXPORT phys_guardrailTargets
  FILE phys_guardrailTargets.cmake
  NAMESPACE phys_guardrail::
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/phys_guardrail
)
