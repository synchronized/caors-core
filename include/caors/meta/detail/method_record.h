// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/vector.h"
#include "caors/core/erased_storage.h"
#include "caors/memory/resource.h"
#include "caors/memory/unique_ptr.h"
#include "caors/meta/detail/argument_access.h"
#include "caors/meta/detail/temporary_memory.h"

#include "caors/meta/metadata_set.h"
#include "caors/meta/method.h"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <type_traits>
#include <utility>

namespace caors::meta::detail {

class method_record;

struct method_resolution {
  const method_record* method = nullptr;
  method_match_kind kind = method_match_kind::none;
  invoke_failure_reason failure_reason = invoke_failure_reason::argument_mismatch;

  [[nodiscard]] bool matched() const noexcept {
    return kind == method_match_kind::exact || kind == method_match_kind::conversion;
  }
};

[[nodiscard]] constexpr method_match_kind
method_match_kind_from_rank(argument_match_rank rank) noexcept {
  switch (rank) {
  case argument_match_rank::exact:
    return method_match_kind::exact;
  case argument_match_rank::conversion:
    return method_match_kind::conversion;
  case argument_match_rank::none:
  default:
    return method_match_kind::none;
  }
}

struct method_signature {
  using resolve_type = meta::type (*)(const registry*) noexcept;

  resolve_type owner = nullptr;
  resolve_type result = nullptr;
  invoke_result_kind return_kind = invoke_result_kind::failed;
  bool const_method = false;
  std::span<const parameter_descriptor> parameters{};
  std::span<const resolve_type> parameter_types{};
};

struct method_ops {
  method_signature signature;
  argument_match_rank (*rank)(std::span<const argument>, argument_resolution_options) noexcept;
  vector<argument> (*prepare)(std::span<const argument>, vector<any>&, argument_resolution_options);
  invoke_result (*invoke)(const void*, const registry*, const void*, std::span<const argument>);
};

// 转换值先于其借用视图构造、后于视图销毁。精确位置调用直接使用调用方的 span。
struct call_frame {
  explicit call_frame(memory::memory_resource* resource)
      : owners(memory::allocator<any>{resource}), arguments(memory::allocator<argument>{resource}) {
  }
  vector<any> owners;
  vector<argument> arguments;
};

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

  [[nodiscard]] argument_match_rank
  match_rank(std::span<const argument> arguments,
             argument_resolution_options options = {}) const noexcept {
    if (!valid())
      return argument_match_rank::none;
    if (arguments.size() == parameter_count() &&
        options.conversion_policy == argument_conversion_policy::exact_only &&
        !options.allow_custom_conversions)
      return ops_->rank(arguments, options);
    temporary_memory_scope scratch{options.scratch_resource};
    options.scratch_resource = scratch.resource();
    if (arguments.size() == parameter_count())
      return ops_->rank(arguments, options);
    vector<argument> completed = complete_positional_arguments(arguments, options);
    return !completed.empty() ? ops_->rank(completed, options) : argument_match_rank::none;
  }

  [[nodiscard]] argument_match_rank
  match_rank(std::span<const named_argument> arguments,
             argument_resolution_options options = {}) const noexcept {
    temporary_memory_scope scratch{options.scratch_resource};
    options.scratch_resource = scratch.resource();
    vector<argument> completed = normalize_named_arguments(arguments, options);
    return !completed.empty() ? ops_->rank(completed, options) : argument_match_rank::none;
  }

  [[nodiscard]] std::span<const parameter_descriptor> parameters() const noexcept {
    return signature().parameters;
  }

  [[nodiscard]] bool same_signature(const method_record& other) const noexcept {
    return valid() && other.valid() && name() == other.name() &&
           const_method() == other.const_method() &&
           std::ranges::equal(parameters(), other.parameters());
  }

  template <typename Arg>
  [[nodiscard]] invoke_result invoke(const void* object, bool mutable_object,
                                     std::span<const Arg> arguments,
                                     argument_resolution_options options = {}) const {
    if (!valid())
      return invoke_result::failed(invoke_failure_reason::invalid_method);
    if (signature().owner) {
      if (!object)
        return invoke_result::failed(invoke_failure_reason::invalid_object);
      if (!const_method() && !mutable_object)
        return invoke_result::failed(invoke_failure_reason::const_violation);
    }

    if constexpr (std::is_same_v<Arg, argument>) {
      if (ops_->rank(arguments, {}) == argument_match_rank::exact)
        return ops_->invoke(state_.data(), options.context, object, arguments);
    }

    temporary_memory_scope scratch{options.scratch_resource};
    options.scratch_resource = scratch.resource();
    call_frame frame{scratch.resource()};
    std::span<const argument> ordered;
    if constexpr (std::is_same_v<Arg, named_argument>) {
      frame.arguments = normalize_named_arguments(arguments, options);
      if (frame.arguments.empty())
        return invoke_result::failed(invoke_failure_reason::argument_mismatch);
      ordered = frame.arguments;
    } else if (arguments.size() == parameter_count()) {
      ordered = arguments;
    } else {
      frame.arguments = complete_positional_arguments(arguments, options);
      if (frame.arguments.empty())
        return invoke_result::failed(invoke_failure_reason::argument_mismatch);
      ordered = frame.arguments;
    }

    if (ops_->rank(ordered, {}) != argument_match_rank::exact) {
      frame.arguments = ops_->prepare(ordered, frame.owners, options);
      if (frame.arguments.size() != parameter_count() || frame.arguments.empty())
        return invoke_result::failed(invoke_failure_reason::argument_mismatch);
      ordered = frame.arguments;
    }

    const auto kind = signature().return_kind;
    if (!frame.owners.empty() &&
        (kind == invoke_result_kind::reference || kind == invoke_result_kind::const_reference))
      return invoke_result::failed(invoke_failure_reason::unsupported_return_value);
    return ops_->invoke(state_.data(), options.context, object, ordered);
  }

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
  [[nodiscard]] argument default_argument_for_parameter(std::size_t parameter_index,
                                                        const registry* context) const {
    const std::size_t count = parameter_count();
    if (parameter_index >= count || count - parameter_index > default_arguments_.size()) {
      return {};
    }

    const std::size_t default_index = count - parameter_index - 1U;
    const auto type = get_parameter_type(parameter_index, context);
    if (!type)
      return {};
    return argument::from(
        any_ref_access::from_erased(*type, default_arguments_[default_index].data(), false));
  }

  [[nodiscard]] vector<argument>
  complete_positional_arguments(std::span<const argument> arguments,
                                argument_resolution_options options) const {
    if (!options.allow_default_arguments || arguments.size() >= parameter_count()) {
      return {};
    }

    const std::size_t missing_count = parameter_count() - arguments.size();
    if (missing_count > default_arguments_.size()) {
      return {};
    }

    vector<argument> completed{memory::allocator<argument>{options.scratch_resource}};
    completed.reserve(parameter_count());
    for (const argument& value : arguments) {
      completed.push_back(value);
    }

    for (std::size_t index = arguments.size(); index < parameter_count(); ++index) {
      completed.push_back(default_argument_for_parameter(index, options.context));
    }

    return completed;
  }

  [[nodiscard]] vector<argument>
  normalize_named_arguments(std::span<const named_argument> arguments,
                            argument_resolution_options options) const {
    if (!options.allow_named_arguments || parameter_count() == 0 ||
        arguments.size() > parameter_count()) {
      return {};
    }

    vector<argument> completed{memory::allocator<argument>{options.scratch_resource}};
    completed.reserve(parameter_count());
    vector<bool> assigned(parameter_count(), false,
                          memory::allocator<bool>{options.scratch_resource});
    for (std::size_t index = 0; index < parameter_count(); ++index) {
      completed.push_back({});
    }

    for (const named_argument& input : arguments) {
      if (!input) {
        return {};
      }

      bool found = false;
      for (std::size_t index = 0; index < parameter_count(); ++index) {
        if (get_parameter_name(index) != input.name) {
          continue;
        }

        if (assigned[index]) {
          return {};
        }

        completed[index] = input.value;
        assigned[index] = true;
        found = true;
        break;
      }

      if (!found) {
        return {};
      }
    }

    for (std::size_t index = 0; index < parameter_count(); ++index) {
      if (assigned[index]) {
        continue;
      }

      if (!options.allow_default_arguments) {
        return {};
      }
      completed[index] = default_argument_for_parameter(index, options.context);
      if (!completed[index])
        return {};
    }

    return completed;
  }

  string_name name_{};
  const method_ops* ops_ = nullptr;
  vector<any> default_arguments_{};
  vector<string_name> parameter_names_{};
  memory::unique_ptr<metadata_set> metadata_{};
  memory::memory_resource* resource_ = &memory::process_resource();
  core::erased_storage state_{};
};

/** @brief 同名成员方法的一组重载。 */
class method_set_record final {
public:
  enum class host_access { unspecified, absent, read_only, read_write };

  method_set_record() noexcept = default;
  explicit method_set_record(string_name method_name,
                             memory::memory_resource* resource = nullptr) noexcept
      : name_(method_name), overloads_(memory::allocator<method_record>{
                                resource != nullptr ? resource : &memory::process_resource()}) {}

  [[nodiscard]] bool valid() const noexcept {
    if (!name_ || overloads_.empty()) {
      return false;
    }

    for (const method_record& method : overloads_) {
      if (!method.valid() || method.name() != name_) {
        return false;
      }
    }

    return true;
  }

  [[nodiscard]] string_name name() const noexcept { return name_; }
  [[nodiscard]] std::size_t overload_count() const noexcept { return overloads_.size(); }

  [[nodiscard]] const method_record* overload_at(std::size_t index) const noexcept {
    return index < overloads_.size() ? &overloads_[index] : nullptr;
  }

  [[nodiscard]] method_record* mutable_overload_at(std::size_t index) noexcept {
    return index < overloads_.size() ? &overloads_[index] : nullptr;
  }

  [[nodiscard]] const method_record* single() const noexcept {
    return overloads_.size() == 1U ? &overloads_.front() : nullptr;
  }

  [[nodiscard]] const method_record* resolve(std::span<const argument> arguments,
                                             argument_resolution_options options = {}) const {
    return match(arguments, options).method;
  }

  [[nodiscard]] method_resolution match(std::span<const argument> arguments,
                                        argument_resolution_options options = {},
                                        host_access host = host_access::unspecified) const;

  [[nodiscard]] invoke_result invoke(const void* object, bool mutable_object,
                                     std::span<const argument> arguments,
                                     argument_resolution_options options = {}) const;

  [[nodiscard]] invoke_result invoke(const void* object, bool mutable_object,
                                     std::span<const named_argument> arguments,
                                     argument_resolution_options options = {}) const;

  [[nodiscard]] const method_record* resolve(std::span<const named_argument> arguments,
                                             argument_resolution_options options = {}) const {
    return match(arguments, options).method;
  }

  [[nodiscard]] method_resolution match(std::span<const named_argument> arguments,
                                        argument_resolution_options options = {},
                                        host_access host = host_access::unspecified) const;

  [[nodiscard]] bool contains_signature(const method_record& method) const noexcept {
    for (const method_record& overload : overloads_) {
      if (overload.same_signature(method)) {
        return true;
      }
    }

    return false;
  }

  [[nodiscard]] std::optional<std::size_t> add_overload(method_record method) {
    if (!method.valid() || method.name() != name_ || contains_signature(method)) {
      return std::nullopt;
    }

    overloads_.push_back(std::move(method));
    return overloads_.size() - 1U;
  }

private:
  template <typename Arg>
  [[nodiscard]] method_resolution
  select(std::span<const Arg> args, argument_resolution_options options, host_access host) const;

  string_name name_{};
  vector<method_record> overloads_{};
};

} // namespace caors::meta::detail
