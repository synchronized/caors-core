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
#include "caors/serialization/codec_ops.h"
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

/** @brief 兼容静态 Codec 可读取的调用方版本。 */
struct field_filter_options {
  /** @brief 由 Codec 解释的版本号，默认值为 0。 */
  std::uint32_t schema_version = 0;
};

/**
 * @brief `std::string_view` 反序列化使用的多段字符串存储。
 *
 * `std::string_view` 不拥有字符数据。反序列化读回 view 字段时，调用方应让该 storage 的生命周期
 * 长于目标对象中所有读回的 view。每次 `store()` 都会追加一段独立字符串，避免多个 view
 * 字段互相覆盖。
 */
struct string_storage {
  explicit string_storage(memory::memory_resource* resource = nullptr)
      : values_(core::make_list<string>(resource)) {}

  [[nodiscard]] std::string_view store(string value) {
    values_.push_back(std::move(value));
    const string& stored = values_.back();
    return {stored.data(), stored.size()};
  }

  void clear() noexcept { values_.clear(); }
  [[nodiscard]] bool empty() const noexcept { return values_.empty(); }
  [[nodiscard]] std::size_t size() const noexcept { return values_.size(); }

private:
  list<string> values_;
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

/** @brief 借用视图反序列化相关的外部存储选项。 */
struct storage_options {
  string_storage* string_view_storage = nullptr;
};

/** @brief 调用方提供的借用 view 反序列化策略。 */
struct borrowed_view_options {
  /**
   * @brief 是否允许解码器写入目标 view 已经绑定的外部缓冲区。
   *
   * 首批实现只接受输入长度与目标缓冲区长度完全一致的情况。
   */
  bool allow_caller_buffer_write = false;
};

/** @brief 单次序列化调度的策略配置。 */
struct context_config {
  field_filter_options fields{};
  polymorphic_options polymorphic{};
  borrowed_view_options borrowed_views{};
};

/** @brief 单次序列化调度可使用的外部服务和解析器。 */
struct context_resolvers {
  external_ref_options external_refs{};
  operation_memory memory{};
};

/** @brief 单次序列化调度的可变运行期状态。 */
struct context_state {
  storage_options storage{};
};

/** @brief 兼容静态 Codec 和字段后端使用的调用上下文。 */
struct context {
  meta::context* type_context = nullptr;
  context_config config{};
  context_resolvers resolvers{};
  context_state state{};

  [[nodiscard]] meta::context& effective_type_context() const noexcept {
    return type_context != nullptr ? *type_context : meta::default_context();
  }

  [[nodiscard]] std::uint32_t effective_schema_version() const noexcept {
    return config.fields.schema_version;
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

  [[nodiscard]] string_storage* effective_string_view_storage() const noexcept {
    return state.storage.string_view_storage;
  }

  /**
   * @brief 判断当前上下文是否满足 codec 的解码前置条件。
   *
   * 调用方缓冲区须显式授权；对象图解码由宿主管理。
   */
  [[nodiscard]] bool satisfies(decode_requirement requirement) const noexcept {
    switch (requirement) {
    case decode_requirement::none:
      return true;
    case decode_requirement::borrowed_storage:
      return effective_string_view_storage() != nullptr;
    case decode_requirement::reference_resolver:
      return effective_external_ref_resolver() != nullptr;
    case decode_requirement::caller_buffer:
      return config.borrowed_views.allow_caller_buffer_write;
    case decode_requirement::object_graph:
      return false;
    }
    return false;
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
