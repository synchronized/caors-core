// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_REGISTRY_REF_H_
#define CAORS_META_REGISTRY_REF_H_

#include "caors/meta/query.h"

namespace caors::meta {

/** @brief 共享持有一次已冻结的注册结果。查询返回的类型和属性视图借用这一代。 */
class registry_ref final {
public:
  registry_ref() = default;
  [[nodiscard]] explicit operator bool() const noexcept { return static_cast<bool>(registry_); }
  /** @brief 按原生类型取得本代视图，未注册类型保留其固有描述。 */
  template <typename T> [[nodiscard]] meta::type resolve() const {
    using U = std::remove_cvref_t<T>;
    return registry_ ? detail::make_type_view(*registry_, detail::static_type_id<U>(),
                                              detail::static_type_record_ptr_of<U>())
                     : meta::type{};
  }
  /** @brief 判断视图是否属于本代。 */
  [[nodiscard]] CAORS_API bool owns(const meta::type& type) const noexcept;

private:
  friend class registry_builder;
  explicit registry_ref(std::shared_ptr<const registry> value) : registry_(std::move(value)) {}
  std::shared_ptr<const registry> registry_;
};

} // namespace caors::meta

#endif
