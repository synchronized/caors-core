// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/result.h"
#include "caors/meta/value/any_ref.h"
#include <memory>

namespace caors::meta {
/** @brief 共享持有只读的原生映射键。注册代和键的原生代码须活过路径。 */
class key_step final {
public:
  /** @brief 复制键及 string_view 的文本。自定义键的副本须独立拥有比较所需的数据。 */
  [[nodiscard]] static CAORS_API result<key_step> copy(const any_ref& key);
  /** @brief 取得键在原注册代中的只读借用。 */
  [[nodiscard]] any_ref ref() const {
    return key_ ? detail::any_ref_access::read_only(key_->borrow()) : any_ref{};
  }

private:
  explicit key_step(std::shared_ptr<const any> key) : key_(std::move(key)) {}
  std::shared_ptr<const any> key_;
};
} // namespace caors::meta
