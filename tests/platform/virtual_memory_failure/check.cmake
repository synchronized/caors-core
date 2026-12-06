# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

execute_process(COMMAND "${PROBE}" RESULT_VARIABLE status ERROR_VARIABLE diagnostic)
if(NOT "${status}" STREQUAL "0")
  message(FATAL_ERROR "释放失败探针未正常完成：${status}，${diagnostic}")
endif()
string(REGEX MATCHALL "CAORS virtual_region release failed:" reports "${diagnostic}")
list(LENGTH reports count)
if(NOT count EQUAL 1 OR NOT diagnostic MATCHES "size=128 error=generic:[0-9]+")
  message(FATAL_ERROR "预期一次含区域大小和系统错误码的析构诊断，实际为：${diagnostic}")
endif()
