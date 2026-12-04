// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/call/argument.h"
#include "caors/meta/cap/facade_base.h"

namespace caors::meta::cap {
/** @brief 按来源类型登记的实参转换操作，转换结果须属于调用方指定的目标注册代。 */
struct argument_conversion_ops {
  using can_convert_fn = bool (*)(meta::type target) noexcept;
  using convert_fn = any (*)(const argument& source, meta::type target);

  can_convert_fn can_convert = nullptr;
  convert_fn convert = nullptr;

  [[nodiscard]] bool valid() const noexcept { return can_convert != nullptr && convert != nullptr; }
};

class argument_conversion_facade;
/** @brief 为原生调用显式登记的自定义实参转换协议。 */
struct argument_conversion {
  using ops_type = argument_conversion_ops;
  using facade_type = argument_conversion_facade;
  static bool validate(const binding<argument_conversion>& binding) noexcept {
    return binding.ops.valid();
  }
};

/** @brief 使用来源类型所属注册代的绑定转换实参，不能转换时返回空值。 */
class argument_conversion_facade final : public facade_base<argument_conversion> {
  friend class meta::type;
  using facade_base::facade_base;

public:
  /** @brief 查询已登记转换声明是否接受目标类型，实际值在调用时转换。 */
  [[nodiscard]] bool can_convert(type target) const noexcept {
    return valid() && target && binding_->ops.can_convert(target);
  }
  [[nodiscard]] any convert(const argument& source, type target) const {
    if (!valid() || !target || !owner_.same_context_type(source.get_type()) ||
        !binding_->ops.can_convert(target))
      return {};
    auto converted = binding_->ops.convert(source, target);
    return converted.get_type().same_context_type(target) ? std::move(converted) : any{};
  }
};
} // namespace caors::meta::cap
