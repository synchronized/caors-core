# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

execute_process(COMMAND "${PROBE}" "[.fatal-probe]"
  RESULT_VARIABLE status ERROR_VARIABLE diagnostic OUTPUT_QUIET)
if(NOT status STREQUAL "73" OR
   NOT diagnostic MATCHES "assert_test[.]cpp:[1-9][0-9]*: CAORS_FATAL: fatal probe")
  message(FATAL_ERROR "未观察到调用位置、致命消息和终止处理器退出码：${status} ${diagnostic}")
endif()
