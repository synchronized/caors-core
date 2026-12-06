# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

cmake_minimum_required(VERSION 3.23)
project(p00_producer LANGUAGES CXX)
find_package(glm 1.0.3 EXACT CONFIG REQUIRED)
add_subdirectory("../../../.." caors)

enable_testing()
foreach(component IN ITEMS base platform memory identity data math)
  add_executable(in_tree_${component} "../consumer/${component}.cpp")
  target_link_libraries(in_tree_${component} PRIVATE caors::${component})
  add_test(NAME in_tree_${component} COMMAND in_tree_${component})
endforeach()
add_executable(in_tree_all ../consumer/math.cpp)
target_link_libraries(in_tree_all PRIVATE caors::caors)
add_test(NAME in_tree_all COMMAND in_tree_all)
if(WIN32 AND CAORS_BUILD_SHARED)
  get_property(cases DIRECTORY PROPERTY TESTS)
  set_tests_properties(${cases} PROPERTIES
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:caors>")
endif()
