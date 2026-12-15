// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/memory/default_resource.h"
#include "caors/meta/detail/method/method_record.h"
#include "caors/meta/method.h"

namespace caors::meta::detail {

struct method_resolution {
  const method_record* method = nullptr;
  method_match_kind kind = method_match_kind::none;
  invoke_failure_reason failure_reason = invoke_failure_reason::argument_mismatch;

  [[nodiscard]] bool matched() const noexcept {
    return kind == method_match_kind::exact || kind == method_match_kind::conversion;
  }
};

/** @brief 同名成员方法的一组重载。 */
class overload_set_record final {
public:
  enum class host_access { unspecified, absent, read_only, read_write };

  overload_set_record() noexcept = default;
  explicit overload_set_record(string_name method_name,
                             caors::memory_resource* resource = nullptr) noexcept
      : name_(method_name), overloads_(caors::allocator<method_record>{
                                resource != nullptr ? resource : &caors::default_resource()}) {}

  [[nodiscard]] bool valid() const noexcept {
    if (!name_ || overloads_.empty()) {
      return false;
    }

    for (const method_record& method : overloads_) {
      if (!method.valid() || method.name != name_) {
        return false;
      }
    }

    return true;
  }

  [[nodiscard]] string_name name() const noexcept { return name_; }
  [[nodiscard]] std::span<const method_record> overloads() const noexcept { return overloads_; }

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
    if (!method.valid() || method.name != name_ || contains_signature(method)) {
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
  caors::vector<method_record> overloads_{};
};

} // namespace caors::meta::detail
