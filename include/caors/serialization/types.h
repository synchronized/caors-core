// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_SERIALIZATION_TYPES_H_
#define CAORS_SERIALIZATION_TYPES_H_

#include "caors/core/containers.h"
#include "caors/core/value/value.h"
#include "caors/memory/resource.h"
#include "caors/meta/type.h"
#include "caors/meta/value/any.h"
#include "caors/result.h"
#include "caors/serialization/error.h"
#include "caors/serialization/external_ref.h"
#include "caors/serialization/field_schema.h"

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <utility>

namespace caors::serialization {

/** @brief 兼容 Reader 识别多态封装的字段名；空值分别使用 `$type` 和 `$value`。 */
struct polymorphic_options {
  string_name type_field{};
  string_name value_field{};
};

/** @brief 运行期构造和销毁相关的序列化语义选项。 */
struct operation_memory {
  /** @brief 目标对象和返回值使用的资源。 */
  memory::memory_resource* result_resource = nullptr;
  /** @brief 单次调用的 scratch 工作内存；为空时使用线程局部 scratch 资源。 */
  memory::memory_resource* scratch_resource = nullptr;
};

/** @brief 兼容旧类型名；新代码使用 `operation_memory`。 */
using memory_options = operation_memory;

/** @brief 单次序列化调度的策略配置。 */
struct context_config {
  polymorphic_options polymorphic{};
};

/** @brief 单次序列化调度可使用的外部服务和解析器。 */
struct context_resolvers {
  external_ref_options external_refs{};
  operation_memory memory{};
};

/** @brief 兼容字段后端使用的调用上下文。 */
struct context {
  meta::context* type_context = nullptr;
  context_config config{};
  context_resolvers resolvers{};

  [[nodiscard]] meta::context& effective_type_context() const noexcept {
    return type_context != nullptr ? *type_context : meta::default_context();
  }

  [[nodiscard]] const serialization::external_ref_resolver_ops*
  effective_external_ref_resolver() const noexcept {
    return resolvers.external_refs.resolver;
  }

  [[nodiscard]] const serialization::external_ref_collector_ops*
  effective_external_ref_collector() const noexcept {
    return resolvers.external_refs.collector;
  }

  [[nodiscard]] external_ref_resolution effective_external_ref_resolution() const noexcept {
    return resolvers.external_refs.resolution;
  }

  [[nodiscard]] memory::memory_resource* effective_result_resource() const noexcept {
    return resolvers.memory.result_resource;
  }

  [[nodiscard]] memory::memory_resource* effective_scratch_resource() const noexcept {
    return resolvers.memory.scratch_resource;
  }
};

/** @brief 序列化中间值构造结果。 */
using value_result = result<core::value>;

} // namespace caors::serialization

#endif
