# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

if(NOT CAORS_BUILD_SHARED OR EMSCRIPTEN)
  return()
endif()

add_library(caors_save_plugin MODULE plugin.cpp)
target_link_libraries(caors_save_plugin PRIVATE caors::serialization_native)
target_compile_definitions(caors_save_plugin PRIVATE CAORS_SAVE_PLUGIN_EXPORT)
set_target_properties(caors_save_plugin PROPERTIES CXX_VISIBILITY_PRESET hidden
  VISIBILITY_INLINES_HIDDEN YES)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  target_compile_options(caors_save_plugin PRIVATE $<$<COMPILE_LANG_AND_ID:CXX,GNU>:-fno-gnu-unique>)
endif()

add_executable(caors_save_plugin_host host.cpp)
target_link_libraries(caors_save_plugin_host PRIVATE caors::caors)
add_dependencies(caors_save_plugin_host caors_save_plugin)
foreach(target IN ITEMS caors_save_plugin caors_save_plugin_host)
  caors_target_compile_warnings(${target})
  set_target_properties(${target} PROPERTIES FOLDER "Tests/Serialization")
endforeach()
add_test(NAME caors.serialization.plugin_lifetime COMMAND caors_save_plugin_host $<TARGET_FILE:caors_save_plugin>)
set_property(TEST caors.serialization.plugin_lifetime APPEND PROPERTY LABELS serialization integration abi lifetime)
set_tests_properties(caors.serialization.plugin_lifetime PROPERTIES TIMEOUT 30)
if(WIN32)
  set_tests_properties(caors.serialization.plugin_lifetime PROPERTIES
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:caors>")
endif()
