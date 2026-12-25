# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

set(TARGET_NAME caors)

add_library(${TARGET_NAME} ${CAORS_EFFECTIVE_LIBRARY_TYPE})
caors_set_target_folder(${TARGET_NAME} Runtime)
add_library(${TARGET_NAME}::${TARGET_NAME} ALIAS ${TARGET_NAME})

include(GNUInstallDirs)

set(CAORS_GENERATED_INCLUDE_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated/include")
set(CAORS_GENERATED_VERSION_HEADER
    "${CAORS_GENERATED_INCLUDE_DIR}/caors/version.h")

file(MAKE_DIRECTORY "${CAORS_GENERATED_INCLUDE_DIR}/caors")
configure_file(
  "${CAORS_ROOT_DIR}/include/caors/version.h.in"
  "${CAORS_GENERATED_VERSION_HEADER}"
  @ONLY
)

file(GLOB_RECURSE LIB_SOURCE CONFIGURE_DEPENDS "*.cpp")
file(
  GLOB_RECURSE LIB_PUBLIC_HEADERS
  CONFIGURE_DEPENDS
  "${CAORS_ROOT_DIR}/include/*.h"
  "${CAORS_ROOT_DIR}/include/*.hpp"
)

target_sources(
  ${TARGET_NAME}
  PRIVATE ${LIB_SOURCE}
  PUBLIC
    FILE_SET HEADERS
    BASE_DIRS
      ${CAORS_ROOT_DIR}/include
      ${CAORS_GENERATED_INCLUDE_DIR}
    FILES
      ${LIB_PUBLIC_HEADERS}
      ${CAORS_GENERATED_VERSION_HEADER}
)

add_library(caors_compile_settings INTERFACE)
caors_set_target_folder(caors_compile_settings Components)
target_compile_features(caors_compile_settings INTERFACE cxx_std_20)
target_compile_options(
  caors_compile_settings
  INTERFACE
    "$<$<AND:$<COMPILE_LANGUAGE:C>,$<C_COMPILER_ID:MSVC>>:/utf-8>"
    "$<$<AND:$<COMPILE_LANGUAGE:CXX>,$<CXX_COMPILER_ID:MSVC>>:/utf-8>"
    "$<$<AND:$<COMPILE_LANGUAGE:CXX>,$<CXX_COMPILER_ID:MSVC>>:/EHsc>"
)

caors_target_asan(caors_compile_settings INTERFACE)

target_include_directories(
  caors_compile_settings
  INTERFACE
    $<BUILD_INTERFACE:${CAORS_GENERATED_INCLUDE_DIR}>
    $<BUILD_INTERFACE:${CAORS_ROOT_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

target_compile_definitions(
  caors_compile_settings
  INTERFACE
    $<$<NOT:$<BOOL:${CAORS_BUILD_SHARED}>>:CAORS_STATIC_DEFINE>
    CAORS_USE_DEBUG_OUTPUT=$<BOOL:${CAORS_USE_DEBUG_OUTPUT}>
    CAORS_USE_LOG=$<BOOL:${CAORS_USE_LOG}>
    CAORS_USE_LOG_SEVERITY=${CAORS_USE_LOG_SEVERITY}
)

target_compile_definitions(${TARGET_NAME} PRIVATE CAORS_BUILDING_LIBRARY)
target_link_libraries(${TARGET_NAME} PRIVATE caors_profiling)
# Linux 的 RUNPATH 只用于直接依赖。普通宿主只链接 CAORS，由运行库定位同目录的 Client。
if(caors_target_SYSTEM STREQUAL "Linux" AND CAORS_BUILD_SHARED AND
   CAORS_PROFILING_BACKEND STREQUAL "TRACY")
  set_property(TARGET caors APPEND PROPERTY INSTALL_RPATH "$ORIGIN")
endif()
target_link_libraries(${TARGET_NAME} PUBLIC
  caors_compile_settings
  "$<BUILD_INTERFACE:caors_glm>"
)

# 各基础入口共享同一份二进制。LINK_ONLY 保留平台链接依赖，隔离聚合入口的数学编译要求。
add_library(caors_base INTERFACE)
caors_set_target_folder(caors_base Components)
target_link_libraries(caors_base INTERFACE
  "$<BUILD_INTERFACE:caors_compile_settings;$<LINK_ONLY:caors>>"
  "$<INSTALL_INTERFACE:caors_runtime::caors>"
)
add_library(caors::base ALIAS caors_base)
set_target_properties(caors_base PROPERTIES EXPORT_NAME base)
install(TARGETS caors_base EXPORT caorsFoundationTargets)

function(caors_add_component component export_set)
  add_library(caors_${component} INTERFACE)
  caors_set_target_folder(caors_${component} Components)
  add_library(caors::${component} ALIAS caors_${component})
  set_target_properties(caors_${component} PROPERTIES EXPORT_NAME ${component})
  target_link_libraries(caors_${component} INTERFACE ${ARGN})
  install(TARGETS caors_${component} EXPORT ${export_set})
endfunction()

caors_add_component(platform caorsFoundationTargets caors_base)
# 让源码和安装包消费方读取同一目标系统，无需额外加载 CaorsBuild。
set_property(TARGET caors_platform PROPERTY CAORS_TARGET_SYSTEM "${caors_target_SYSTEM}")
set_property(TARGET caors_platform APPEND PROPERTY EXPORT_PROPERTIES CAORS_TARGET_SYSTEM)
caors_add_component(memory caorsFoundationTargets caors_base)
caors_add_component(containers caorsFoundationTargets caors_memory)
caors_add_component(identity caorsFoundationTargets caors_containers)
caors_add_component(core caorsFoundationTargets caors_identity caors_containers)
caors_add_component(data caorsFoundationTargets caors_core caors_containers)
caors_add_component(meta caorsFoundationTargets caors_data caors_core caors_identity)
caors_add_component(events caorsFoundationTargets caors_core caors_containers)
caors_add_component(diagnostics caorsFoundationTargets caors_containers)
caors_add_component(execution caorsFoundationTargets caors_core caors_platform)
caors_add_component(background caorsFoundationTargets caors_execution)
caors_add_component(async caorsFoundationTargets caors_execution)
caors_add_component(jobs caorsFoundationTargets caors_execution)
caors_add_component(background_async caorsFoundationTargets caors_background caors_async)
caors_add_component(async_jobs caorsFoundationTargets caors_async caors_jobs)
caors_add_component(events_async caorsFoundationTargets caors_events caors_async)
caors_add_component(events_execution caorsFoundationTargets caors_events caors_execution)
caors_add_component(execution_diagnostics caorsFoundationTargets caors_execution caors_diagnostics)
caors_add_component(jobs_diagnostics caorsFoundationTargets caors_jobs caors_diagnostics)
caors_add_component(memory_containers caorsFoundationTargets caors_memory caors_containers)
caors_add_component(memory_diagnostics caorsFoundationTargets caors_memory caors_diagnostics)
caors_add_component(serialization_schema caorsFoundationTargets caors_data)
caors_add_component(serialization_format caorsFoundationTargets caors_serialization_schema)
caors_add_component(serialization_native caorsFoundationTargets caors_serialization_format caors_meta)
caors_add_component(math caorsGlmTargets caors_base caors_glm)
caors_add_component(math_identity caorsGlmTargets caors_math caors_identity)
caors_add_component(math_meta caorsGlmTargets caors_math_identity caors_meta)
caors_add_component(math_serialization caorsGlmTargets caors_math_identity caors_serialization_native)
install(EXPORT caorsFoundationTargets NAMESPACE caors:: DESTINATION ${CAORS_INSTALL_CMAKEDIR})

caors_target_compile_warnings(${TARGET_NAME})
if(caors_target_SYSTEM MATCHES "^Windows")
  target_link_libraries(${TARGET_NAME} PRIVATE bcrypt)
endif()
if(NOT caors_target_SYSTEM STREQUAL "Emscripten")
  find_package(Threads REQUIRED)
  target_link_libraries(${TARGET_NAME} PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
endif()

set_target_properties(${TARGET_NAME} PROPERTIES
  VERSION "${PROJECT_VERSION}"
  SOVERSION "${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}"
  CXX_VISIBILITY_PRESET hidden
  C_VISIBILITY_PRESET hidden
  VISIBILITY_INLINES_HIDDEN YES
)
# 静态库默认可并入共享宿主，宿主仍可显式配置覆盖。
if(NOT DEFINED CMAKE_POSITION_INDEPENDENT_CODE)
  set_property(TARGET ${TARGET_NAME} PROPERTY POSITION_INDEPENDENT_CODE ON)
endif()

install(
  TARGETS ${TARGET_NAME} caors_compile_settings
  EXPORT caorsTargets
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
  FILE_SET HEADERS DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

install(
  EXPORT caorsTargets
  NAMESPACE ${TARGET_NAME}::
  DESTINATION ${CAORS_INSTALL_CMAKEDIR}
)

# 两组导入名指向同一制品。基础入口可先加载，聚合入口在请求它的目录解析数学依赖。
install(EXPORT caorsTargets FILE caorsRuntimeTargets.cmake
  NAMESPACE caors_runtime:: DESTINATION ${CAORS_INSTALL_CMAKEDIR})
