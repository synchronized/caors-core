// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/containers/vector.h"
#include "caors/core/erased_storage.h"
#include "caors/memory/resource.h"
#include "caors/memory/default_resource.h"
#include "caors/memory/unique_ptr.h"
#include "caors/meta/detail/method/parameters.h"

#include "caors/meta/metadata_set.h"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <type_traits>
#include <utility>

namespace caors::meta::detail {

/**
 * @brief 底层成员方法反射元信息。
 *
 * 方法调用支持成员函数指针、全局函数指针和 module 级 callable。参数通过 `argument` 传入，
 * 返回值通过 `invoke_result` 区分失败、`void` 成功、拥有值返回和引用返回。
 */
struct method_record final {
  string_name name{};
  const method_ops* ops = nullptr;

  method_record() noexcept = default;

  method_record(string_name method_name, const method_ops& operations,
                caors::memory_resource* resource)
      : name(method_name), ops(&operations),
        resource_(resource ? resource : &caors::default_resource()) {}

  template <typename Callable>
  method_record(string_name method_name, const method_ops& operations, Callable&& callable,
                caors::memory_resource* resource = nullptr)
      : method_record(method_name, operations, resource) {
    ensure_details().state.emplace<std::decay_t<Callable>>(std::forward<Callable>(callable));
  }

  method_record(const method_record&) = delete;
  method_record& operator=(const method_record&) = delete;
  method_record(method_record&&) noexcept = default;
  method_record& operator=(method_record&& other) noexcept {
    if (this != &other) {
      std::destroy_at(this);
      std::construct_at(this, std::move(other));
    }
    return *this;
  }
  ~method_record() = default;

  [[nodiscard]] bool valid() const noexcept {
    return !name.empty() && ops && (ops->signature.owner || callable());
  }

  [[nodiscard]] const metadata_set& metadata() const noexcept {
    return details_ ? details_->metadata : empty_metadata_set();
  }
  [[nodiscard]] metadata_set& ensure_metadata() { return ensure_details().metadata; }

  [[nodiscard]] const method_parameters& parameters() const {
    if (details_)
      return details_->parameters;
    static const method_parameters empty;
    return empty;
  }

  [[nodiscard]] const method_signature& signature() const noexcept {
    static constexpr method_signature empty{};
    return ops ? ops->signature : empty;
  }

  [[nodiscard]] meta::type get_owner_type(const registry* context = nullptr) const noexcept {
    return signature().owner ? signature().owner(context) : meta::type{};
  }
  [[nodiscard]] meta::type get_return_type(const registry* context = nullptr) const noexcept {
    return signature().result ? signature().result(context) : meta::type{};
  }
  [[nodiscard]] std::size_t parameter_count() const noexcept { return signature().parameters.size(); }

  [[nodiscard]] bool matches_arguments(std::span<const argument> arguments,
                                       argument_resolution_options options = {}) const {
    return match_rank(arguments, options) != argument_match_rank::none;
  }

  [[nodiscard]] bool matches_arguments(std::span<const named_argument> arguments,
                                       argument_resolution_options options = {}) const {
    return match_rank(arguments, options) != argument_match_rank::none;
  }

  [[nodiscard]] CAORS_API argument_match_rank match_rank(
      std::span<const argument> arguments, argument_resolution_options options = {}) const;

  [[nodiscard]] CAORS_API argument_match_rank
  match_rank(std::span<const named_argument> arguments,
             argument_resolution_options options = {}) const;

  [[nodiscard]] bool same_signature(const method_record& other) const noexcept {
    return valid() && other.valid() && name == other.name &&
           signature().const_method == other.signature().const_method &&
           std::ranges::equal(signature().parameters, other.signature().parameters);
  }

  // 调用方已校验宿主，并确认所有位置实参逐项精确匹配。
  [[nodiscard]] invoke_result invoke_exact(const registry* context, const void* object,
                                          std::span<const argument> args) const {
    return ops->invoke(callable(), context, object, args);
  }

  [[nodiscard]] CAORS_API invoke_result invoke(const void* object, bool mutable_object,
                                               std::span<const argument> arguments,
                                               argument_resolution_options options = {}) const;

  [[nodiscard]] CAORS_API invoke_result invoke(const void* object, bool mutable_object,
                                               std::span<const named_argument> arguments,
                                               argument_resolution_options options = {}) const;

  [[nodiscard]] CAORS_API error add_default_argument(any value);
  [[nodiscard]] CAORS_API error add_parameter_name(string_name parameter_name);

private:
  // 编译期绑定的成员方法只需操作表。参数名、默认值、注解和模块调用目标按需存储。
  struct method_details {
    explicit method_details(memory_resource& resource)
        : parameters(resource), metadata(resource), state(resource) {}
    method_parameters parameters;
    metadata_set metadata;
    caors::erased_storage state;
  };

  [[nodiscard]] method_details& ensure_details() {
    if (!details_)
      details_ = caors::make_unique<method_details>(resource_, *resource_);
    return *details_;
  }
  [[nodiscard]] const void* callable() const noexcept {
    return details_ ? details_->state.data() : nullptr;
  }

  caors::memory_resource* resource_ = &caors::default_resource();
  caors::unique_ptr<method_details> details_;

  template <typename Arg>
  [[nodiscard]] invoke_result invoke_impl(const void* object, bool mutable_object,
                                          std::span<const Arg> arguments,
                                          argument_resolution_options options) const;

};

} // namespace caors::meta::detail
