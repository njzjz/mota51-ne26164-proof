cmake_minimum_required(VERSION 3.20)
project(mota51_dual_proof LANGUAGES CXX)

if(NOT DEFINED CMAKE_CXX_COMPILER_LAUNCHER)
  find_program(MOTA51_CCACHE ccache)
  if(MOTA51_CCACHE)
    set(CMAKE_CXX_COMPILER_LAUNCHER "${MOTA51_CCACHE}")
  endif()
endif()

function(mota51_enable_warnings target)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endfunction()

# Core deterministic replay and rules verification library
add_library(mota51_core src/game.cpp src/replay.cpp)
target_compile_features(mota51_core PUBLIC cxx_std_20)
target_include_directories(mota51_core PUBLIC include)
mota51_enable_warnings(mota51_core)

# Minimal deterministic verifier CLI
add_executable(mota51 src/main.cpp)
target_link_libraries(mota51 PRIVATE mota51_core)
mota51_enable_warnings(mota51)

# C++20 machine-proof verifiers (all linked directly against mota51_core)
set(PROOF_TARGETS
  exact_ledger
  theorem1_census
  theorem2_tools
  theorem3_phase1cd_dp
  theorem4_phase2cd_dp
  theorem6_altar_global
  te_theorem1_census
  te_theorem2_tools_keys
  te_theorem3_phase1cd_dp
  te_theorem4_phase2cd_dp
  te_theorem6_altar_global
)
foreach(pt ${PROOF_TARGETS})
  add_executable(${pt} "proofs/${pt}.cpp")
  target_link_libraries(${pt} PRIVATE mota51_core)
  mota51_enable_warnings(${pt})
endforeach()

include(CTest)
if(BUILD_TESTING)
  add_executable(mota51_core_test tests/core_tests.cpp)
  target_link_libraries(mota51_core_test PRIVATE mota51_core)
  target_compile_definitions(mota51_core_test PRIVATE MOTA51_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
  mota51_enable_warnings(mota51_core_test)
  add_test(NAME core_tests COMMAND mota51_core_test)

  add_test(NAME verify_ne26164_tokens COMMAND mota51 verify "${CMAKE_CURRENT_SOURCE_DIR}/routes/ne26164.tokens")
  add_test(NAME verify_ne26164_h5route COMMAND mota51 verify "${CMAKE_CURRENT_SOURCE_DIR}/routes/ne26164.h5route")
  add_test(NAME verify_te41477_tokens COMMAND mota51 verify "${CMAKE_CURRENT_SOURCE_DIR}/routes/te41477.tokens")
endif()
