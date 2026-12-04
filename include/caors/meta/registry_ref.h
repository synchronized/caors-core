// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_REGISTRY_REF_H_
#define CAORS_META_REGISTRY_REF_H_

#include "caors/base/containers.h"
#include "caors/meta/query.h"
#include "caors/meta/module.h"

namespace caors::meta {

/** @brief 共享持有一次已冻结的注册结果。查询返回的类型和属性视图借用这一代。 */
class registry_ref final {
public:
  registry_ref() = default;
  [[nodiscard]] explicit operator bool() const noexcept { return static_cast<bool>(registry_); }
  /** @brief 按原生类型取得本代视图，未注册类型保留其固有描述。 */
  template <typename T> [[nodiscard]] meta::type resolve() const {
    return registry_ ? detail::resolve_native_type<T>(registry_.get()) : meta::type{};
  }
  /** @brief 将已有类型视图解析到本代。未登记时仅保留原生描述，空输入返回空视图。 */
  [[nodiscard]] CAORS_API meta::type resolve(meta::type source) const;
  /** @brief 按运行期 ID 查询本代已登记类型，未命中返回空视图。 */
  [[nodiscard]] CAORS_API meta::type resolve(type_id id) const;
  /** @brief 按稳定 GUID 查询本代已登记类型，未命中返回空视图。 */
  [[nodiscard]] CAORS_API meta::type resolve(caors::guid id) const;
  /** @brief 按名称查询本代已登记类型，未命中的名称不会被驻留。 */
  [[nodiscard]] CAORS_API meta::type resolve(std::string_view name) const;
  /** @brief 按已驻留名称查询本代已登记类型。 */
  [[nodiscard]] CAORS_API meta::type resolve(string_name name) const;
  /** @brief 按名称查找本代模块。空代或未登记时返回空视图，未知名称不会被驻留。 */
  [[nodiscard]] CAORS_API module_view find_module(std::string_view name) const;
  [[nodiscard]] CAORS_API module_view find_module(string_name name) const;
  /** @brief 枚举本代已登记类型，顺序未指定。返回的视图借用本代。 */
  [[nodiscard]] CAORS_API base::vector<meta::type> types() const;
  /** @brief 判断视图是否属于本代。 */
  [[nodiscard]] CAORS_API bool owns(const meta::type& type) const noexcept;

private:
  friend class registry_builder;
  explicit registry_ref(std::shared_ptr<const registry> value) : registry_(std::move(value)) {}
  std::shared_ptr<const registry> registry_;
};

} // namespace caors::meta

#endif
