# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

if(EMSCRIPTEN)
  return()
endif()

add_library(caors_callback_lifetime_module MODULE module.cpp)
target_compile_features(caors_callback_lifetime_module PRIVATE cxx_std_20)
caors_target_compile_warnings(caors_callback_lifetime_module)
caors_target_asan(caors_callback_lifetime_module PRIVATE)
add_executable(caors_callback_lifetime_test host.cpp)
target_link_libraries(caors_callback_lifetime_test PRIVATE caors::caors)
caors_target_compile_warnings(caors_callback_lifetime_test)
add_dependencies(caors_callback_lifetime_test caors_callback_lifetime_module)
if(WIN32 AND CAORS_BUILD_SHARED)
  add_custom_command(TARGET caors_callback_lifetime_test POST_BUILD COMMAND
    ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:caors> $<TARGET_FILE_DIR:caors_callback_lifetime_test>)
endif()
add_test(NAME caors.platform.callback_lifetime
  COMMAND caors_callback_lifetime_test $<TARGET_FILE:caors_callback_lifetime_module>)
