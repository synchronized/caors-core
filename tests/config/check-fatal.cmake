# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

function(check_fatal filter expected)
  execute_process(COMMAND "${PROBE}" "${filter}"
    RESULT_VARIABLE status ERROR_VARIABLE diagnostic OUTPUT_QUIET)
  if(NOT status STREQUAL "73" OR NOT diagnostic MATCHES "${expected}")
    message(FATAL_ERROR "未观察到调用位置、致命消息和终止处理器退出码：${status} ${diagnostic}")
  endif()
endfunction()

check_fatal("[.fatal-probe]" "assert_test[.]cpp:[1-9][0-9]*: CAORS_FATAL: fatal probe")
check_fatal("[.empty-function-probe]" "unique_function[.]h:[1-9][0-9]*: CAORS_FATAL: empty unique_function")
