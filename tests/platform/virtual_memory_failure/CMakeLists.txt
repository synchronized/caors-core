# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

# 同一所有权实现链接测试后端，确定性覆盖内核拒绝释放的低频路径。
add_executable(caors_vm_failure_test probe.cpp
  ${CAORS_ROOT_DIR}/src/caors/platform/virtual_memory.cpp)
caors_set_target_folder(caors_vm_failure_test Tests/Platform)
target_compile_features(caors_vm_failure_test PRIVATE cxx_std_20)
target_include_directories(caors_vm_failure_test PRIVATE
  ${CAORS_ROOT_DIR}/include ${CAORS_ROOT_DIR}/src/caors/platform)
target_compile_definitions(caors_vm_failure_test PRIVATE CAORS_STATIC_DEFINE)
target_compile_options(caors_vm_failure_test PRIVATE "$<$<CXX_COMPILER_ID:MSVC>:/utf-8>")
caors_target_compile_warnings(caors_vm_failure_test)
caors_target_asan(caors_vm_failure_test PRIVATE)
add_test(NAME caors.platform.virtual_memory_failure
  COMMAND "${CMAKE_COMMAND}" "-DPROBE=$<TARGET_FILE:caors_vm_failure_test>"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/check.cmake")
caors_configure_test(caors.platform.virtual_memory_failure PROJECT caors MODULES platform TYPE contract RISKS allocation)
