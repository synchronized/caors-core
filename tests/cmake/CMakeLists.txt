# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

# 子工程复用当前生成器，避免无语言测试在只有 Ninja 的环境里回退到 Make。
set(CAORS_TEST_GENERATOR_ARGS -G "${CMAKE_GENERATOR}")
if(CMAKE_GENERATOR_PLATFORM)
  list(APPEND CAORS_TEST_GENERATOR_ARGS -A "${CMAKE_GENERATOR_PLATFORM}")
endif()
if(CMAKE_GENERATOR_TOOLSET)
  list(APPEND CAORS_TEST_GENERATOR_ARGS -T "${CMAKE_GENERATOR_TOOLSET}")
endif()

set(CAORS_PARENT_PROJECT_TEST_COMMAND
    "${CMAKE_COMMAND}"
    -S "${CMAKE_CURRENT_SOURCE_DIR}/parent_project"
    -B "${CMAKE_CURRENT_BINARY_DIR}/parent_project"
    ${CAORS_TEST_GENERATOR_ARGS}
    "-DCAORS_SOURCE_DIR:PATH=${CAORS_ROOT_DIR}"
    "-DCMAKE_C_COMPILER:FILEPATH=${CMAKE_C_COMPILER}"
    "-DCMAKE_CXX_COMPILER:FILEPATH=${CMAKE_CXX_COMPILER}"
)
add_test(NAME caors.cmake.parent_project COMMAND ${CAORS_PARENT_PROJECT_TEST_COMMAND})

foreach(CAORS_TEST_LIBRARY_TYPE IN ITEMS STATIC SHARED)
  add_test(NAME caors.cmake.parent_${CAORS_TEST_LIBRARY_TYPE}
    COMMAND ${CAORS_PARENT_PROJECT_TEST_COMMAND}
      -B "${CMAKE_CURRENT_BINARY_DIR}/parent_${CAORS_TEST_LIBRARY_TYPE}"
      "-DCAORS_TEST_LIBRARY_TYPE=${CAORS_TEST_LIBRARY_TYPE}")
endforeach()

foreach(CAORS_DEPENDENCY_CASE IN ITEMS complete base_only incompatible unknown
                                      ctrack_complete ctrack_incompatible ctrack_unknown)
  add_test(NAME caors.cmake.catch_${CAORS_DEPENDENCY_CASE}
    COMMAND ${CAORS_PARENT_PROJECT_TEST_COMMAND}
      -S "${CMAKE_CURRENT_SOURCE_DIR}/dependency_project"
      -B "${CMAKE_CURRENT_BINARY_DIR}/catch_${CAORS_DEPENDENCY_CASE}"
      "-DCAORS_DEPENDENCY_CASE=${CAORS_DEPENDENCY_CASE}")
  if(NOT CAORS_DEPENDENCY_CASE STREQUAL "complete" AND
     NOT CAORS_DEPENDENCY_CASE STREQUAL "ctrack_complete")
    set_tests_properties(caors.cmake.catch_${CAORS_DEPENDENCY_CASE} PROPERTIES WILL_FAIL TRUE)
  endif()
endforeach()

add_test(NAME caors.cmake.dependency_cache
  COMMAND "${CMAKE_COMMAND}"
    "-DCAORS_SOURCE_DIR=${CAORS_ROOT_DIR}"
    "-DCAORS_TEST_BINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}/dependency-cache-contract"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/dependency_cache_test.cmake")
include("${CAORS_ROOT_DIR}/cmake/caors_testing.cmake")
caors_configure_test(caors.cmake.dependency_cache TIMEOUT 90 LABELS cmake)

add_test(NAME caors.cmake.build_consumer
  COMMAND ${CMAKE_COMMAND} -S "${CMAKE_CURRENT_SOURCE_DIR}/build_consumer"
    -B "${CMAKE_CURRENT_BINARY_DIR}/build_consumer/${CMAKE_GENERATOR}"
    ${CAORS_TEST_GENERATOR_ARGS}
    "-DCAORS_BUILD_SOURCE=${CAORS_ROOT_DIR}")
caors_configure_test(caors.cmake.build_consumer TIMEOUT 90 LABELS cmake)

foreach(case IN ITEMS web_shared unknown_target mixed_sources)
  add_test(NAME caors.cmake.reject_${case}
    COMMAND "${CMAKE_COMMAND}"
      "-DCAORS_BUILD_SOURCE=${CAORS_ROOT_DIR}"
      "-DCASE=${case}"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/check_build_rejection.cmake")
  caors_configure_test(caors.cmake.reject_${case} TIMEOUT 90 LABELS cmake)
endforeach()
