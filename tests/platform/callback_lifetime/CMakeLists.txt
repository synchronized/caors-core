# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

if(caors_target_SYSTEM STREQUAL "Emscripten")
  return()
endif()

add_library(caors_callback_lifetime_module MODULE module.cpp)
caors_set_target_folder(caors_callback_lifetime_module Tests/Platform)
target_link_libraries(caors_callback_lifetime_module PRIVATE caors::caors)
# 避免 GNU 唯一符号使加载器保留测试模块，掩盖真实卸载顺序。
if(caors_target_SYSTEM STREQUAL "Linux")
  target_compile_options(caors_callback_lifetime_module PRIVATE
    $<$<COMPILE_LANG_AND_ID:CXX,GNU>:-fno-gnu-unique>)
endif()
caors_target_compile_warnings(caors_callback_lifetime_module)
caors_target_asan(caors_callback_lifetime_module PRIVATE)
add_executable(caors_callback_lifetime_test host.cpp)
caors_set_target_folder(caors_callback_lifetime_test Tests/Platform)
target_link_libraries(caors_callback_lifetime_test PRIVATE caors::caors)
caors_target_compile_warnings(caors_callback_lifetime_test)
add_dependencies(caors_callback_lifetime_test caors_callback_lifetime_module)
if(caors_target_SYSTEM MATCHES "^Windows" AND CAORS_BUILD_SHARED)
  add_custom_command(TARGET caors_callback_lifetime_test POST_BUILD COMMAND
    ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:caors> $<TARGET_FILE_DIR:caors_callback_lifetime_test>)
endif()
add_test(NAME caors.platform.callback_lifetime
  COMMAND caors_callback_lifetime_test $<TARGET_FILE:caors_callback_lifetime_module>)
caors_configure_test(caors.platform.callback_lifetime PROJECT caors MODULES platform TYPE integration RISKS lifetime)
