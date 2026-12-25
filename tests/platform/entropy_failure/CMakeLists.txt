# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

if(NOT caors_target_SYSTEM STREQUAL "Linux")
  return()
endif()
# 静态编入同一测试程序，让链接器替换真正的系统调用，也能覆盖共享库配置。
add_executable(caors_entropy_failure_test linux.cpp
  "${CAORS_ROOT_DIR}/src/caors/base/error.cpp"
  "${CAORS_ROOT_DIR}/src/caors/platform/secure_random.cpp"
  "${CAORS_ROOT_DIR}/src/caors/identity/guid/guid.cpp")
caors_set_target_folder(caors_entropy_failure_test Tests/Platform)
target_compile_features(caors_entropy_failure_test PRIVATE cxx_std_20)
target_compile_definitions(caors_entropy_failure_test PRIVATE CAORS_STATIC_DEFINE)
target_include_directories(caors_entropy_failure_test PRIVATE "${CAORS_ROOT_DIR}/include")
target_link_options(caors_entropy_failure_test PRIVATE -Wl,--wrap=getentropy)
caors_target_compile_warnings(caors_entropy_failure_test)
caors_target_asan(caors_entropy_failure_test PRIVATE)
add_test(NAME caors.platform.entropy_failure COMMAND caors_entropy_failure_test)
caors_configure_test(caors.platform.entropy_failure PROJECT caors MODULES platform TYPE contract)
