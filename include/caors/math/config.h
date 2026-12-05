// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include <glm/ext/quaternion_float.hpp>
#include <glm/glm.hpp>

// 检查 GLM 生效的配置，即使下游先包含 GLM 也能发现约定冲突。
static_assert(GLM_CONFIG_CLIP_CONTROL == GLM_CLIP_CONTROL_RH_ZO,
              "CAORS requires right-handed GLM with zero-to-one clip depth");
static_assert(sizeof(glm::vec2) == 8 && sizeof(glm::vec3) == 12 && sizeof(glm::vec4) == 16 &&
                  sizeof(glm::mat3) == 36 && sizeof(glm::mat4) == 64 && sizeof(glm::quat) == 16 &&
                  alignof(glm::vec4) == alignof(float) && alignof(glm::quat) == alignof(float),
              "CAORS requires packed GLM types");
#if defined(GLM_FORCE_QUAT_DATA_WXYZ) || defined(GLM_FORCE_QUAT_DATA_XYZW)
#error "CAORS requires GLM's default quaternion layout and constructor order"
#endif
