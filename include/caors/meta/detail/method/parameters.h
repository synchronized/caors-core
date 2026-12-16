// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/memory/default_resource.h"
#include "caors/meta/detail/method/ops.h"
#include "caors/meta/error.h"

namespace caors::meta::detail {

// 每次登记独有的形参名和尾部默认值。原生形参类型由静态签名共享。
class method_parameters final {
public:
  explicit method_parameters(caors::memory_resource& resource = caors::default_resource())
      : defaults_(caors::allocator<any>{resource}),
        names_(caors::allocator<string_name>{resource}) {}

  [[nodiscard]] error add_name(const method_signature& signature, string_name name);
  [[nodiscard]] error add_default(const method_signature& signature, any&& value);
  [[nodiscard]] std::size_t default_count() const noexcept { return defaults_.size(); }
  [[nodiscard]] string_name name_at(std::size_t index) const noexcept {
    return index < names_.size() ? names_[index] : string_name{};
  }
  [[nodiscard]] std::optional<std::size_t> find_name(string_name name) const noexcept;

  // 数量一致的位置调用直接借用输入；需要重排或补齐时借用调用方提供的临时存储。
  [[nodiscard]] std::optional<std::span<const argument>>
  bind(const method_signature& signature, std::span<const argument> input,
       caors::vector<argument>& ordered, argument_resolution_options options) const;
  [[nodiscard]] std::optional<std::span<const argument>>
  bind(const method_signature& signature, std::span<const named_argument> input,
       caors::vector<argument>& ordered, argument_resolution_options options) const;

private:
  [[nodiscard]] argument borrow_default(const method_signature& signature, std::size_t index,
                                        const registry* context) const;
  caors::vector<any> defaults_;
  caors::vector<string_name> names_;
};

} // namespace caors::meta::detail
