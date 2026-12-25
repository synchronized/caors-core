# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

if(NOT CAORS_BUILD_SHARED)
  return()
endif()

set(plugins caors_events_plugin_a caors_events_plugin_b)
foreach(plugin IN LISTS plugins)
  add_library(${plugin} MODULE plugin.cpp)
  caors_set_target_folder(${plugin} Tests/Events)
  target_link_libraries(${plugin} PRIVATE caors::caors)
  target_compile_definitions(${plugin} PRIVATE CAORS_EVENT_FIXTURE_EXPORT)
  caors_target_compile_warnings(${plugin})
  set_target_properties(${plugin} PROPERTIES
    CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN YES)
  if(caors_target_SYSTEM STREQUAL "Linux")
    target_compile_options(${plugin} PRIVATE $<$<COMPILE_LANG_AND_ID:CXX,GNU>:-fno-gnu-unique>)
  endif()
endforeach()

add_executable(caors_events_host host.cpp)
caors_set_target_folder(caors_events_host Tests/Events)
target_link_libraries(caors_events_host PRIVATE caors::caors)
caors_target_compile_warnings(caors_events_host)
add_dependencies(caors_events_host ${plugins})
if(MSVC)
  set_target_properties(caors_events_host ${plugins}
    PROPERTIES MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
endif()
add_test(NAME caors.events.shared_dispatcher COMMAND caors_events_host
  $<TARGET_FILE:caors_events_plugin_a> $<TARGET_FILE:caors_events_plugin_b>)
caors_configure_test(caors.events.shared_dispatcher PROJECT caors MODULES events TYPE integration RISKS abi lifetime)
if(caors_target_SYSTEM MATCHES "^Windows")
  set_tests_properties(caors.events.shared_dispatcher PROPERTIES
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:caors>")
endif()
