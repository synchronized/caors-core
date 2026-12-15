// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/detail/method/method_record.h"
#include "caors/meta/method.h"

#include <cstdint>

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

  [[nodiscard]] string_name name() const noexcept { return name_; }
  [[nodiscard]] std::span<const method_record> overloads() const noexcept {
    return {data_, count_};
  }
  [[nodiscard]] const method_record* single() const noexcept {
    return count_ == 1 ? data_ : nullptr;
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

private:
  template <typename Arg>
  [[nodiscard]] method_resolution
  select(std::span<const Arg> args, argument_resolution_options options, host_access host) const;

  string_name name_{};
  friend class method_store;
  // 登记时只用下标。移交后缓存首地址，查询不必反查所属类型或模块。
  std::uint32_t first_{};
  std::uint32_t count_{};
  const method_record* data_ = nullptr;
};

} // namespace caors::meta::detail
