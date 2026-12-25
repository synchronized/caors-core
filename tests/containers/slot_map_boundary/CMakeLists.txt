# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

if(NOT CAORS_BUILD_SHARED)
  return()
endif()
add_library(caors_slot_map_peer SHARED peer.cpp)
caors_set_target_folder(caors_slot_map_peer Tests/Containers)
target_link_libraries(caors_slot_map_peer PRIVATE caors::caors)
set_target_properties(caors_slot_map_peer PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON CXX_VISIBILITY_PRESET default)
caors_target_compile_warnings(caors_slot_map_peer)
add_executable(caors_slot_map_boundary_test host.cpp)
caors_set_target_folder(caors_slot_map_boundary_test Tests/Containers)
target_link_libraries(caors_slot_map_boundary_test PRIVATE caors_slot_map_peer caors::caors)
caors_target_compile_warnings(caors_slot_map_boundary_test)
add_test(NAME caors.containers.slot_map_boundary COMMAND caors_slot_map_boundary_test)
caors_configure_test(caors.containers.slot_map_boundary PROJECT caors MODULES containers TYPE integration RISKS abi)
if(caors_target_SYSTEM MATCHES "^Windows")
  set_tests_properties(caors.containers.slot_map_boundary PROPERTIES
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:caors>")
endif()
