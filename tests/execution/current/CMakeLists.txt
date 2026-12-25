# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

add_executable(caors_execution_current_test host.cpp)
caors_set_target_folder(caors_execution_current_test Tests/Execution)
target_link_libraries(caors_execution_current_test PRIVATE caors::caors Catch2::Catch2WithMain)
caors_target_compile_warnings(caors_execution_current_test)
if(CAORS_BUILD_SHARED)
  add_library(caors_execution_current_peer SHARED peer.cpp)
  caors_set_target_folder(caors_execution_current_peer Tests/Execution)
  target_link_libraries(caors_execution_current_peer PRIVATE caors::caors)
  set_target_properties(caors_execution_current_peer PROPERTIES
    WINDOWS_EXPORT_ALL_SYMBOLS ON CXX_VISIBILITY_PRESET default)
  caors_target_compile_warnings(caors_execution_current_peer)
  target_link_libraries(caors_execution_current_test PRIVATE caors_execution_current_peer)
else()
  target_sources(caors_execution_current_test PRIVATE peer.cpp)
endif()
add_test(NAME caors.execution.current COMMAND caors_execution_current_test)
caors_configure_test(caors.execution.current PROJECT caors MODULES execution TYPE unit RISKS concurrency)
if(caors_target_SYSTEM MATCHES "^Windows" AND CAORS_BUILD_SHARED)
  set_tests_properties(caors.execution.current PROPERTIES
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:caors>")
endif()
