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
set_property(TEST caors.no_exceptions.consumer APPEND PROPERTY LABELS no_exceptions consumer)
add_test(NAME caors.no_exceptions.fatal
  COMMAND "${CMAKE_COMMAND}" "-DPROBE=$<TARGET_FILE:caors_no_exceptions_test>"
    "-DEMULATOR=$<TARGET_PROPERTY:caors_no_exceptions_test,CROSSCOMPILING_EMULATOR>"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/check-fatal.cmake")
set_property(TEST caors.no_exceptions.fatal APPEND PROPERTY LABELS no_exceptions contract)
if(WIN32 AND CAORS_BUILD_SHARED)
  set_tests_properties(caors.no_exceptions.consumer caors.no_exceptions.fatal PROPERTIES
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:caors>")
endif()
