# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

# 源码与安装消费使用同一检查。生成表达式与间接配置仍由 math/config.h 核验生效布局。
function(_caors_validate_glm expected_version diagnostic)
  if(NOT TARGET glm::glm-header-only OR NOT DEFINED glm_VERSION OR
     NOT glm_VERSION VERSION_EQUAL expected_version)
    set(${diagnostic} "需要 glm::glm-header-only 及对应的 glm_VERSION=${expected_version}" PARENT_SCOPE)
    return()
  endif()
  get_target_property(definitions glm::glm-header-only INTERFACE_COMPILE_DEFINITIONS)
  foreach(definition IN LISTS definitions)
    if(definition MATCHES "^GLM_FORCE_(LEFT_HANDED|DEFAULT_ALIGNED_GENTYPES|QUAT_DATA_WXYZ|QUAT_DATA_XYZW)(=|$)")
      set(${diagnostic} "GLM 配置与 CAORS 布局或坐标系冲突：${definition}" PARENT_SCOPE)
      return()
    endif()
  endforeach()
  set(${diagnostic} "" PARENT_SCOPE)
endfunction()
