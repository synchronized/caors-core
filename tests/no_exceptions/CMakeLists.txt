# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

add_executable(caors_no_exceptions_test main.cpp)
caors_set_target_folder(caors_no_exceptions_test Tests/NoExceptions)
target_link_libraries(caors_no_exceptions_test PRIVATE caors::caors)
# 源文件选项最后生效，覆盖宿主默认的异常开关。库仍沿用正常构建配置。
if(MSVC)
  set_property(SOURCE main.cpp APPEND PROPERTY COMPILE_OPTIONS /EHs-c-)
else()
  set_property(SOURCE main.cpp APPEND PROPERTY COMPILE_OPTIONS -fno-exceptions)
endif()
add_test(NAME caors.no_exceptions.consumer COMMAND caors_no_exceptions_test)
caors_configure_test(caors.no_exceptions.consumer PROJECT caors MODULES no_exceptions TYPE consumer RISKS allocation)
add_test(NAME caors.no_exceptions.fatal
  COMMAND "${CMAKE_COMMAND}" "-DPROBE=$<TARGET_FILE:caors_no_exceptions_test>"
    "-DEMULATOR=$<TARGET_PROPERTY:caors_no_exceptions_test,CROSSCOMPILING_EMULATOR>"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/check-fatal.cmake")
caors_configure_test(caors.no_exceptions.fatal PROJECT caors MODULES no_exceptions TYPE contract)
if(caors_target_SYSTEM MATCHES "^Windows" AND CAORS_BUILD_SHARED)
  set_tests_properties(caors.no_exceptions.consumer caors.no_exceptions.fatal PROPERTIES
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:caors>")
endif()
