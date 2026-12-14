# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

add_executable(caors_no_exceptions_test main.cpp)
target_link_libraries(caors_no_exceptions_test PRIVATE caors::caors)
# 源文件选项最后生效，覆盖宿主默认的异常开关。库仍沿用正常构建配置。
if(MSVC)
  set_property(SOURCE main.cpp APPEND PROPERTY COMPILE_OPTIONS /EHs-c-)
else()
  set_property(SOURCE main.cpp APPEND PROPERTY COMPILE_OPTIONS -fno-exceptions)
endif()
add_test(NAME caors.no_exceptions.consumer COMMAND caors_no_exceptions_test)
if(WIN32 AND CAORS_BUILD_SHARED)
  set_tests_properties(caors.no_exceptions.consumer PROPERTIES
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:caors>")
endif()
