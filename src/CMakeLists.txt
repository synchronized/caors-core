# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

set(TARGET_NAME caors)

add_library(${TARGET_NAME} ${CAORS_EFFECTIVE_LIBRARY_TYPE})
set_target_properties(${TARGET_NAME} PROPERTIES EXPORT_NAME runtime)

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

target_compile_features(${TARGET_NAME} PUBLIC cxx_std_20)
# 原型沿用现有二进制，仅把 GLM 的编译要求留给 Math 消费者。
target_link_libraries(${TARGET_NAME} PRIVATE "$<BUILD_INTERFACE:caors_glm>")
foreach(component IN ITEMS base platform memory identity data math)
  add_library(p00_${component} INTERFACE)
  add_library(caors::${component} ALIAS p00_${component})
  set_target_properties(p00_${component} PROPERTIES EXPORT_NAME ${component})
  target_link_libraries(p00_${component} INTERFACE ${TARGET_NAME})
endforeach()
target_link_libraries(p00_math INTERFACE caors_glm)
add_library(p00_all INTERFACE)
add_library(caors::caors ALIAS p00_all)
set_target_properties(p00_all PROPERTIES EXPORT_NAME caors)
target_link_libraries(p00_all INTERFACE p00_base p00_platform p00_memory p00_identity p00_data p00_math)
install(TARGETS p00_base p00_platform p00_memory p00_identity p00_data EXPORT caorsTargets)
install(TARGETS p00_math p00_all EXPORT caorsMathTargets)
install(EXPORT caorsMathTargets NAMESPACE caors:: DESTINATION "${CAORS_INSTALL_CMAKEDIR}")
caors_target_compile_warnings(${TARGET_NAME})
if(WIN32)
  target_link_libraries(${TARGET_NAME} PRIVATE bcrypt)
endif()
if(NOT EMSCRIPTEN)
  find_package(Threads REQUIRED)
  target_link_libraries(${TARGET_NAME} PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
endif()

target_compile_options(
  ${TARGET_NAME}
  PUBLIC
    "$<$<AND:$<COMPILE_LANGUAGE:C>,$<C_COMPILER_ID:MSVC>>:/utf-8>"
    "$<$<AND:$<COMPILE_LANGUAGE:CXX>,$<CXX_COMPILER_ID:MSVC>>:/utf-8>"
    "$<$<AND:$<COMPILE_LANGUAGE:CXX>,$<CXX_COMPILER_ID:MSVC>>:/EHsc>"
)

caors_target_asan(${TARGET_NAME} PUBLIC)

target_include_directories(
  ${TARGET_NAME}
  PUBLIC
    $<BUILD_INTERFACE:${CAORS_GENERATED_INCLUDE_DIR}>
    $<BUILD_INTERFACE:${CAORS_ROOT_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

target_compile_definitions(
  ${TARGET_NAME}
  PRIVATE
    CAORS_BUILDING_LIBRARY
  PUBLIC
    $<$<NOT:$<BOOL:${CAORS_BUILD_SHARED}>>:CAORS_STATIC_DEFINE>
    CAORS_USE_DEBUG_OUTPUT=$<BOOL:${CAORS_USE_DEBUG_OUTPUT}>
    CAORS_USE_LOG=$<BOOL:${CAORS_USE_LOG}>
    CAORS_USE_LOG_SEVERITY=${CAORS_USE_LOG_SEVERITY}
)

set_target_properties(${TARGET_NAME} PROPERTIES
  FOLDER "Core"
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
  TARGETS ${TARGET_NAME}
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
