// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/memory/resource/default_resource.h"
#include "caors/meta/detail/method/data.h"
#include "caors/meta/method.h"

namespace caors::meta::detail {

struct method_resolution {
  const method_data* method = nullptr;
  method_match_kind kind = method_match_kind::none;
  invoke_failure_reason failure_reason = invoke_failure_reason::argument_mismatch;

  [[nodiscard]] bool matched() const noexcept {
    return kind == method_match_kind::exact || kind == method_match_kind::conversion;
  }
};

/** @brief 同名成员方法的一组重载。 */
class overload_set_data final {
public:
  enum class host_access { unspecified, absent, read_only, read_write };

  overload_set_data() noexcept = default;
  explicit overload_set_data(string_name method_name,
                             memory::memory_resource* resource = nullptr) noexcept
      : name_(method_name), overloads_(memory::allocator<method_data>{
                                resource != nullptr ? resource : &memory::default_resource()}) {}

  [[nodiscard]] bool valid() const noexcept {
    if (!name_ || overloads_.empty()) {
      return false;
    }

    for (const method_data& method : overloads_) {
      if (!method.valid() || method.name != name_) {
        return false;
      }
    }

    return true;
  }

  [[nodiscard]] string_name name() const noexcept { return name_; }
  [[nodiscard]] std::span<const method_data> overloads() const noexcept { return overloads_; }

  [[nodiscard]] method_data* mutable_overload_at(std::size_t index) noexcept {
    return index < overloads_.size() ? &overloads_[index] : nullptr;
  }

  [[nodiscard]] const method_data* single() const noexcept {
    return overloads_.size() == 1U ? &overloads_.front() : nullptr;
  }

  [[nodiscard]] const method_data* resolve(std::span<const argument> arguments,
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

  [[nodiscard]] const method_data* resolve(std::span<const named_argument> arguments,
                                             argument_resolution_options options = {}) const {
    return match(arguments, options).method;
  }

  [[nodiscard]] method_resolution match(std::span<const named_argument> arguments,
                                        argument_resolution_options options = {},
                                        host_access host = host_access::unspecified) const;

  [[nodiscard]] bool contains_signature(const method_data& method) const noexcept {
    for (const method_data& overload : overloads_) {
      if (overload.same_signature(method)) {
        return true;
      }
    }

    return false;
  }

  [[nodiscard]] std::optional<std::size_t> add_overload(method_data method) {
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
  caors::containers::vector<method_data> overloads_{};
};

} // namespace caors::meta::detail
