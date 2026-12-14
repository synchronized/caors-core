# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

# 无异常调用方的致命错误必须同时走到诊断与终止处理器。普通非零退出不算通过。
execute_process(COMMAND ${EMULATOR} "${PROBE}" --fatal
  RESULT_VARIABLE status ERROR_VARIABLE diagnostic OUTPUT_QUIET TIMEOUT 30)
if(NOT status STREQUAL "73" OR
   NOT diagnostic MATCHES "unique_function[.]h:[1-9][0-9]*: CAORS_FATAL: empty unique_function")
  message(FATAL_ERROR "无异常调用方未按契约终止，退出状态 ${status}，诊断 ${diagnostic}")
endif()
