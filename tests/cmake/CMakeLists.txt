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

get_property(build_modules GLOBAL PROPERTY CAORS_BUILD_MODULE_DIR)
set(CAORS_PARENT_PROJECT_TEST_COMMAND
    "${CMAKE_COMMAND}"
    -S "${CMAKE_CURRENT_SOURCE_DIR}/parent_project"
    -B "${CMAKE_CURRENT_BINARY_DIR}/parent_project"
    ${CAORS_TEST_GENERATOR_ARGS}
    "-DCAORS_TEST_BUILD_MODULES:PATH=${build_modules}"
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
                                      ctrack_complete ctrack_incompatible ctrack_unknown
                                      glm_package glm_package_incomplete glm_parent glm_conflict glm_invalid
                                      pinned_sources pinned_package pinned_parent pinned_mismatch pinned_major
                                      ctrack_pinned ctrack_package glm_pinned)
  set(dependency_probe)
  if(NOT CAORS_DEPENDENCY_CASE MATCHES "^(complete|ctrack_complete|glm_package|glm_parent|pinned_sources|pinned_package|pinned_parent|ctrack_pinned|ctrack_package)$")
    set(dependency_probe "${CMAKE_COMMAND}" "-DCASE=${CAORS_DEPENDENCY_CASE}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/check_dependency_rejection.cmake" --)
  endif()
  add_test(NAME caors.cmake.catch_${CAORS_DEPENDENCY_CASE}
    COMMAND ${dependency_probe} ${CAORS_PARENT_PROJECT_TEST_COMMAND}
      -S "${CMAKE_CURRENT_SOURCE_DIR}/dependency_project"
      -B "${CMAKE_CURRENT_BINARY_DIR}/catch_${CAORS_DEPENDENCY_CASE}"
      "-DCAORS_DEPENDENCY_CASE=${CAORS_DEPENDENCY_CASE}")
endforeach()

add_test(NAME caors.cmake.cache_script
  COMMAND "${CMAKE_COMMAND}" "-DENTRY=${CAORS_ROOT_DIR}/scripts/cache.cmake"
    "-DMODULES=${build_modules}" -P "${CMAKE_CURRENT_SOURCE_DIR}/check_cache_script.cmake")

add_test(NAME caors.cmake.bootstrap_rejection
  COMMAND "${CMAKE_COMMAND}" "-DENTRY=${CAORS_ROOT_DIR}/cmake/CaorsBuild.cmake"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/check_bootstrap.cmake")

add_test(NAME caors.cmake.bootstrap_offline
  COMMAND "${CMAKE_COMMAND}" "-DENTRY=${CAORS_ROOT_DIR}/cmake/CaorsBuild.cmake"
    "-DGENERATOR_ARGS=${CAORS_TEST_GENERATOR_ARGS}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/check_bootstrap_offline.cmake")

get_property(contract_tests DIRECTORY PROPERTY TESTS)
foreach(test IN LISTS contract_tests)
  caors_configure_test("${test}" PROJECT caors MODULES cmake TYPE contract)
endforeach()

# 仅安装构建模块，不要求 Runtime 或目标工具链。安装和消费使用隔离目录。
set(build_prefix "${CMAKE_CURRENT_BINARY_DIR}/build-only-prefix")
add_test(NAME caors.cmake.install_build
  COMMAND "${CMAKE_COMMAND}" --install "${PROJECT_BINARY_DIR}" --component CaorsBuild
    --config "$<CONFIG>" --prefix "${build_prefix}")
set_tests_properties(caors.cmake.install_build PROPERTIES FIXTURES_SETUP caors_build_only)
get_property(build_version GLOBAL PROPERTY CAORS_BUILD_VERSION)
add_test(NAME caors.cmake.installed_build_consumer
  COMMAND ${CMAKE_COMMAND} -S "${CMAKE_CURRENT_SOURCE_DIR}/build_consumer"
    -B "${CMAKE_CURRENT_BINARY_DIR}/installed_build_consumer"
    ${CAORS_TEST_GENERATOR_ARGS}
    "-DEXPECTED_BUILD_VERSION=${build_version}"
    "-DCaorsBuild_DIR=${build_prefix}/${CMAKE_INSTALL_LIBDIR}/cmake/CaorsBuild"
    "-DCMAKE_FIND_USE_PACKAGE_REGISTRY=FALSE")
set_tests_properties(caors.cmake.installed_build_consumer PROPERTIES FIXTURES_REQUIRED caors_build_only)
foreach(test IN ITEMS caors.cmake.install_build caors.cmake.installed_build_consumer)
  caors_configure_test("${test}" PROJECT caors MODULES cmake TYPE consumer)
endforeach()
