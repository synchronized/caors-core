# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

if(caors_target_SYSTEM STREQUAL "Linux")
  add_executable(caors_platform_affinity_test affinity_test.cpp)
  caors_set_target_folder(caors_platform_affinity_test Tests/Platform)
  target_link_libraries(caors_platform_affinity_test PRIVATE caors::caors)
  caors_target_compile_warnings(caors_platform_affinity_test)
  # 让共享库和静态库两种消费方式都使用本测试进程提供的亲和性查询。
  set_target_properties(caors_platform_affinity_test PROPERTIES ENABLE_EXPORTS ON)
  add_test(NAME caors.platform.affinity COMMAND caors_platform_affinity_test)
  caors_configure_test(caors.platform.affinity PROJECT caors MODULES platform TYPE contract)
endif()
