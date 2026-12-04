// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/vector.h"
#include "caors/core/erased_storage.h"
#include "caors/memory/resource.h"
#include "caors/memory/unique_ptr.h"
#include "caors/meta/detail/method/ops.h"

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
class method_record final {
public:
  method_record() noexcept = default;

  template <typename Callable>
  method_record(string_name method_name, const method_ops& ops, Callable&& callable,
                memory::memory_resource* resource = nullptr)
      : name_(method_name), ops_(&ops),
        default_arguments_(
            memory::allocator<any>{resource != nullptr ? resource : &memory::process_resource()}),
        parameter_names_(memory::allocator<string_name>{
            resource != nullptr ? resource : &memory::process_resource()}),
        resource_(resource != nullptr ? resource : &memory::process_resource()),
        state_(*resource_) {
    state_.emplace<std::decay_t<Callable>>(std::forward<Callable>(callable));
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

  [[nodiscard]] bool valid() const noexcept { return !name_.empty() && state_.data() != nullptr; }

  [[nodiscard]] string_name name() const noexcept { return name_; }
  [[nodiscard]] bool const_method() const noexcept { return signature().const_method; }
  [[nodiscard]] const metadata_set& metadata() const noexcept {
    return metadata_ ? *metadata_ : empty_metadata_set();
  }

  [[nodiscard]] metadata_set& mutable_metadata() {
    if (!metadata_)
      metadata_ = memory::make_unique<metadata_set>(resource_, *resource_);
    return *metadata_;
  }

  [[nodiscard]] const method_signature& signature() const noexcept {
    static constexpr method_signature empty{};
    return ops_ ? ops_->signature : empty;
  }

  [[nodiscard]] meta::type get_owner_type(const registry* context = nullptr) const noexcept {
    return signature().owner ? signature().owner(context) : meta::type{};
  }
  [[nodiscard]] meta::type get_return_type(const registry* context = nullptr) const noexcept {
    return signature().result ? signature().result(context) : meta::type{};
  }
  [[nodiscard]] std::size_t parameter_count() const noexcept { return parameters().size(); }

  [[nodiscard]] std::optional<meta::type>
  get_parameter_type(std::size_t index, const registry* context = nullptr) const noexcept {
    if (index < parameter_count()) {
      if (auto type = signature().parameter_types[index](context))
        return type;
    }
    return std::nullopt;
  }

  [[nodiscard]] string_name get_parameter_name(std::size_t index) const noexcept {
    return index < parameter_names_.size() ? parameter_names_[index] : string_name{};
  }

  [[nodiscard]] bool matches_arguments(std::span<const argument> arguments,
                                       argument_resolution_options options = {}) const noexcept {
    return match_rank(arguments, options) != argument_match_rank::none;
  }

  [[nodiscard]] bool matches_arguments(std::span<const named_argument> arguments,
                                       argument_resolution_options options = {}) const noexcept {
    return match_rank(arguments, options) != argument_match_rank::none;
  }

  [[nodiscard]] CAORS_API argument_match_rank match_rank(
      std::span<const argument> arguments, argument_resolution_options options = {}) const noexcept;

  [[nodiscard]] CAORS_API argument_match_rank
  match_rank(std::span<const named_argument> arguments,
             argument_resolution_options options = {}) const noexcept;

  [[nodiscard]] std::span<const parameter_descriptor> parameters() const noexcept {
    return signature().parameters;
  }

  [[nodiscard]] bool same_signature(const method_record& other) const noexcept {
    return valid() && other.valid() && name() == other.name() &&
           const_method() == other.const_method() &&
           std::ranges::equal(parameters(), other.parameters());
  }

  [[nodiscard]] CAORS_API invoke_result invoke(const void* object, bool mutable_object,
                                               std::span<const argument> arguments,
                                               argument_resolution_options options = {}) const;

  [[nodiscard]] CAORS_API invoke_result invoke(const void* object, bool mutable_object,
                                               std::span<const named_argument> arguments,
                                               argument_resolution_options options = {}) const;

  [[nodiscard]] std::size_t default_argument_count() const noexcept {
    return default_arguments_.size();
  }

  [[nodiscard]] bool add_default_argument(any value) {
    if (!value || default_arguments_.size() >= parameter_count()) {
      return false;
    }

    const std::size_t parameter_index = parameter_count() - default_arguments_.size() - 1U;
    const std::optional<meta::type> parameter_type = get_parameter_type(parameter_index);
    if (!parameter_type.has_value() || !*parameter_type ||
        parameter_type->id() != value.get_type().id() || parameter_type->size() != value.size() ||
        parameter_type->alignment() != value.alignment()) {
      return false;
    }

    // 存储随声明移交，使用签名的静态原生描述，避免借用默认值来源的注册表。
    value.type_ = *parameter_type;
    default_arguments_.push_back(std::move(value));
    return true;
  }

  [[nodiscard]] bool add_parameter_name(string_name name) {
    if (!name || parameter_names_.size() >= parameter_count()) {
      return false;
    }

    for (string_name existing : parameter_names_) {
      if (existing == name) {
        return false;
      }
    }

    parameter_names_.push_back(name);
    return true;
  }

private:
  template <typename Arg>
  [[nodiscard]] invoke_result invoke_impl(const void* object, bool mutable_object,
                                          std::span<const Arg> arguments,
                                          argument_resolution_options options) const;

  [[nodiscard]] argument default_argument_for_parameter(std::size_t parameter_index,
                                                        const registry* context) const;

  [[nodiscard]] vector<argument>
  complete_positional_arguments(std::span<const argument> arguments,
                                argument_resolution_options options) const;

  [[nodiscard]] vector<argument>
  normalize_named_arguments(std::span<const named_argument> arguments,
                            argument_resolution_options options) const;

  string_name name_{};
  const method_ops* ops_ = nullptr;
  vector<any> default_arguments_{};
  vector<string_name> parameter_names_{};
  memory::unique_ptr<metadata_set> metadata_{};
  memory::memory_resource* resource_ = &memory::process_resource();
  core::erased_storage state_{};
};

} // namespace caors::meta::detail
