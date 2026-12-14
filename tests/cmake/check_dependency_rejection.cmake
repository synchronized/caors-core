# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

cmake_minimum_required(VERSION 3.23)
# 不能把无关的编译器探测失败、路径错误或超时判为依赖拒绝。
set(base_only "Catch2::Catch2WithMain")
set(incompatible "Catch2_VERSION")
set(unknown "Catch2_VERSION")
set(ctrack_incompatible "ctrack_VERSION")
set(ctrack_unknown "ctrack_VERSION")
set(glm_package_incomplete "glm::glm-header-only")
set(glm_conflict "GLM_FORCE_LEFT_HANDED")
set(glm_invalid "CAORS_GLM_PROVIDER")
if(NOT DEFINED ${CASE} OR NOT CMAKE_ARGV4 STREQUAL "--")
  message(FATAL_ERROR "未知用例或缺少配置命令：${CASE}")
endif()
math(EXPR last "${CMAKE_ARGC} - 1")
set(command)
foreach(index RANGE 5 ${last})
  list(APPEND command "${CMAKE_ARGV${index}}")
endforeach()
execute_process(COMMAND ${command} RESULT_VARIABLE status
                OUTPUT_VARIABLE output ERROR_VARIABLE diagnostic ENCODING UTF-8)
if(NOT status MATCHES "^[1-9][0-9]*$" OR NOT diagnostic MATCHES "${${CASE}}")
  message(FATAL_ERROR "${CASE} 未产生预期诊断：${output}\n${diagnostic}")
endif()
message(STATUS "${CASE} 已按预期拒绝：${${CASE}}")
