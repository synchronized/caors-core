// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/result.h"
#include "caors/containers/string.h"
#include "caors/containers/vector.h"
#include "caors/data/value.h"
#include "caors/identity/stable_type_id.h"
#include "caors/identity/type_id.h"
#include "caors/memory/resource.h"

#include <cstddef>
#include <optional>

namespace caors::serialization {

/** @brief 发生错误的计划执行阶段。 */
enum class plan_phase {
  build,
  capture,
  construct,
  restore_into,
  replace,
  scan_references,
  encode,
  decode
};

/** @brief 计划构建或采集失败的位置。路径从根到出错位置，字段名或十进制元素下标均由错误拥有。 */
struct plan_error {
  error cause;
  caors::vector<caors::string> path{};
  /** @brief 策略冲突或指定协议不可用时，列出相关策略名。 */
  caors::vector<caors::string> candidates{};
  /** @brief 后端提供的输入字节偏移，从零起算。 */
  std::optional<std::size_t> offset{};
  /** @brief 已知的原生类型及持久身份；未注册 GUID 的类型仍有原生 ID。 */
  caors::type_id native_type{};
  caors::stable_type_id stable_id{};
  std::optional<plan_phase> phase{};
};

/** @brief 原生执行选项。根深度为 1；指定的资源须活过依赖它的临时对象或结果。 */
struct execution_options {
  std::size_t max_depth = 64;
  std::size_t max_nodes = 1024U * 1024U;
  std::size_t max_container_items = 1024U * 1024U;
  std::size_t max_string_bytes = 64U * 1024U * 1024U;
  bool ignore_unknown_fields = false;
  bool allow_intern = false;
  caors::memory_resource* scratch_resource = nullptr;
  caors::memory_resource* result_resource = nullptr;
  /** @brief 单个逻辑二进制值的最大字节数。 */
  std::size_t max_binary_bytes = 64U * 1024U * 1024U;
  /** @brief 单份普通配置输入或输出的最大字节数。 */
  std::size_t max_bytes = 64U * 1024U * 1024U;
};

/** @brief 序列化中间值构造结果。 */
using value_result = result<caors::value>;

} // namespace caors::serialization
