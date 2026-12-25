# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

add_executable(caors_async_frame_test frame_test.cpp)
caors_set_target_folder(caors_async_frame_test Tests/Async)
target_link_libraries(caors_async_frame_test PRIVATE caors::caors Catch2::Catch2WithMain)
caors_target_compile_warnings(caors_async_frame_test)
if(CAORS_BUILD_SHARED)
  add_library(caors_async_frame_peer SHARED peer.cpp)
  caors_set_target_folder(caors_async_frame_peer Tests/Async)
  target_link_libraries(caors_async_frame_peer PRIVATE caors::caors)
  set_target_properties(caors_async_frame_peer PROPERTIES
    WINDOWS_EXPORT_ALL_SYMBOLS ON CXX_VISIBILITY_PRESET default)
  caors_target_compile_warnings(caors_async_frame_peer)
  target_link_libraries(caors_async_frame_test PRIVATE caors_async_frame_peer)
else()
  target_sources(caors_async_frame_test PRIVATE peer.cpp)
endif()
add_test(NAME caors.async.frame COMMAND caors_async_frame_test)
caors_configure_test(caors.async.frame PROJECT caors MODULES async TYPE unit RISKS allocation lifetime)
if(caors_target_SYSTEM MATCHES "^Windows" AND CAORS_BUILD_SHARED)
  set_tests_properties(caors.async.frame PROPERTIES
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:caors>")
endif()
