# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

# 在独立静态宿主内替换普通 operator new，确保注入覆盖库内部的标准分配。
if(NOT CAORS_BUILD_SHARED)
  add_executable(caors_jobs_admission_test allocation_test.cpp)
  caors_set_target_folder(caors_jobs_admission_test Tests/Jobs)
  target_link_libraries(caors_jobs_admission_test PRIVATE caors::async_jobs)
  add_test(NAME caors.jobs.admission COMMAND caors_jobs_admission_test)
  caors_configure_test(caors.jobs.admission PROJECT caors MODULES jobs TYPE unit RISKS allocation)
  set_tests_properties(caors.jobs.admission PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 90)
endif()
