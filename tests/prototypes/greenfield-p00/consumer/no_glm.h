// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#if defined(GLM_FORCE_DEPTH_ZERO_TO_ONE) || __has_include(<glm/glm.hpp>)
#error "非 Math 消费者意外取得 GLM 配置或头文件"
#endif
