# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

# 只配置调用目录已注册的测试，测试开关与执行入口归宿主管理。
function(caors_configure_test name)
  cmake_parse_arguments(PARSE_ARGV 1 arg "" "TIMEOUT;WORKING_DIRECTORY" "LABELS")
  if(NOT TEST "${name}" OR arg_UNPARSED_ARGUMENTS OR arg_KEYWORDS_MISSING_VALUES)
    message(FATAL_ERROR "测试未注册或属性无效：${name}")
  endif()
  if(DEFINED arg_TIMEOUT)
    if(NOT arg_TIMEOUT MATCHES "^[1-9][0-9]*$")
      message(FATAL_ERROR "TIMEOUT 必须为正整数秒")
    endif()
    set_property(TEST "${name}" PROPERTY TIMEOUT "${arg_TIMEOUT}")
  endif()
  if(DEFINED arg_WORKING_DIRECTORY)
    set_property(TEST "${name}" PROPERTY WORKING_DIRECTORY "${arg_WORKING_DIRECTORY}")
  endif()
  if(arg_LABELS)
    set_property(TEST "${name}" APPEND PROPERTY LABELS ${arg_LABELS})
  endif()
endfunction()
