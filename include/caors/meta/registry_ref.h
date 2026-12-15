// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/containers/vector.h"
#include "caors/meta/module.h"
#include "caors/meta/resolve.h"

namespace caors::meta {

/** @brief 共享持有一次已冻结的注册结果。查询返回的类型和属性视图借用这一代。 */
class registry_ref final {
public:
  registry_ref() = default;
  [[nodiscard]] explicit operator bool() const noexcept { return static_cast<bool>(registry_); }
  /** @brief 借用已发布的只读注册表。调用前须确认本代非空。 */
  [[nodiscard]] const registry& operator*() const& noexcept { return *registry_; }
  const registry& operator*() const&& = delete;
  /** @brief 按原生类型取得本代视图，未注册类型保留其固有描述。 */
  template <typename T> [[nodiscard]] meta::type resolve() const& {
    return registry_ ? meta::resolve<T>(*registry_) : meta::type{};
  }
  /** @brief 将已有类型视图解析到本代。未登记时仅保留原生描述，空输入返回空视图。 */
  [[nodiscard]] CAORS_API meta::type resolve(meta::type source) const&;
  /** @brief 按运行期 ID 查询本代已登记类型，未命中返回空视图。 */
  [[nodiscard]] CAORS_API meta::type resolve(type_id id) const&;
  /** @brief 按持久类型身份在本代重新绑定。空身份或未登记时返回空视图。 */
  [[nodiscard]] CAORS_API meta::type resolve(stable_type_id id) const&;
  /** @brief 按名称查询本代已登记类型，未命中的名称不会被驻留。 */
  [[nodiscard]] CAORS_API meta::type resolve(std::string_view name) const&;
  /** @brief 按已驻留名称查询本代已登记类型。 */
  [[nodiscard]] CAORS_API meta::type resolve(string_name name) const&;
  /** @brief 按名称查找本代模块。空代或未登记时返回空视图，未知名称不会被驻留。 */
  [[nodiscard]] CAORS_API module find_module(std::string_view name) const&;
  [[nodiscard]] CAORS_API module find_module(string_name name) const&;
  /** @brief 枚举本代已登记类型，顺序未指定。返回的视图借用本代。 */
  [[nodiscard]] CAORS_API caors::vector<meta::type> types() const&;
  // 临时所有者在完整表达式结束时销毁，不能从中取出借用视图。
  template <typename T> meta::type resolve() const&& = delete;
  meta::type resolve(meta::type) const&& = delete;
  meta::type resolve(type_id) const&& = delete;
  meta::type resolve(stable_type_id) const&& = delete;
  meta::type resolve(std::string_view) const&& = delete;
  meta::type resolve(string_name) const&& = delete;
  meta::module find_module(std::string_view) const&& = delete;
  meta::module find_module(string_name) const&& = delete;
  caors::vector<meta::type> types() const&& = delete;

  /** @brief 判断视图是否属于本代。 */
  [[nodiscard]] CAORS_API bool owns(const meta::type& type) const noexcept;

private:
  friend class registry_builder;
  explicit registry_ref(std::shared_ptr<const registry> value) : registry_(std::move(value)) {}
  std::shared_ptr<const registry> registry_;
};

} // namespace caors::meta
