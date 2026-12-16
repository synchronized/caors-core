// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/detail/type/descriptor.h"
#include "caors/meta/type.h"

namespace caors::meta::detail {

/**
 * @brief `meta::type` 的内部访问口。
 *
 * 普通代码不应使用本类型。它只用于 meta 内部实现跨翻译单元访问 `type` 私有状态，
 * 避免把多个 detail 自由函数都声明为 `type` 的 friend。
 */
class type_access final {
public:
  [[nodiscard]] static type make(const registry* registry, const type_record* data) noexcept {
    // 模块没有所属 C++ 类型，仍需保留用于解析签名的注册代。
    return type{registry, data && data->descriptor ? data : nullptr};
  }

  [[nodiscard]] static const registry* registry_of(const type& value) noexcept {
    return value.registry_;
  }

  [[nodiscard]] static type from_native(const registry* registry,
                                        const type_descriptor* native) noexcept {
    return native ? type{registry, &native->native_record} : type{};
  }
  [[nodiscard]] static const type_descriptor* native_of(const type& value) noexcept {
    return value.record_ ? value.record_->descriptor : nullptr;
  }
  [[nodiscard]] static const type_record* record_of(const type& value) noexcept {
    return value.record_;
  }
  [[nodiscard]] static const type_record* registered_record_of(const type& value) noexcept {
    const auto* record = value.record_;
    return record && record != &record->descriptor->native_record ? record : nullptr;
  }
};

} // namespace caors::meta::detail
