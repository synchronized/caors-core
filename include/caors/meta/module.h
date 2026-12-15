// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/export.h"
#include "caors/meta/detail/method/callable_signature.h"
#include "caors/meta/method.h"
#include "caors/meta/property.h"

#include <memory>
#include <string_view>
#include <type_traits>
#include <utility>

namespace caors::meta {

class registry_builder;
class registry_ref;
class registry;

namespace detail {
struct method_record;
class module_record;
struct property_record;
} // namespace detail

/** @brief 冻结注册代中的 module 借用视图。调用方须保持该代有效。 */
class CAORS_API module final {
public:
  module() noexcept = default;

  [[nodiscard]] bool valid() const noexcept;
  [[nodiscard]] explicit operator bool() const noexcept { return valid(); }
  [[nodiscard]] string_name name() const noexcept;
  /** @brief 按登记顺序借用本模块声明的属性，须保持注册代有效。 */
  [[nodiscard]] property_range properties() const noexcept;
  [[nodiscard]] property find_property(string_name name) const;
  [[nodiscard]] property find_property(std::string_view name) const;
  /** @brief 按登记顺序借用本模块声明的方法重载组，须保持注册代有效。 */
  [[nodiscard]] method_range methods() const noexcept;
  /** @brief 返回按登记顺序的首个同名方法。未命中返回空视图，不检查唯一性或匹配参数。 */
  [[nodiscard]] method find_method(string_name name) const;
  [[nodiscard]] method find_method(std::string_view name) const;
  /** @brief 返回完整的同名重载组。未命中返回空视图，要求唯一时使用 single()。 */
  [[nodiscard]] overload_set find_overloads(string_name name) const;
  [[nodiscard]] overload_set find_overloads(std::string_view name) const;

  /** @brief 按名同步调用模块函数，使用本注册代精确匹配原生位置实参。 */
  template <typename... Args>
  [[nodiscard]] invoke_result invoke(std::string_view name, Args&&... args) const {
    const auto group = find_overloads(name);
    const detail::native_arguments<Args...> call{group.context(), std::forward<Args>(args)...};
    return group.invoke_positional(call.values, {}, call.allow_reference);
  }

private:
  friend class registry_ref;
  module(const registry* registry, const detail::module_record* data) noexcept;

  // 全局成员没有声明类型，但仍在本代解析参数和结果。
  meta::type scope_{};

  const detail::module_record* data_ = nullptr;
};

/**
 * @brief module 注册构建器，用于即时注册全局属性和全局函数。
 *
 * 与持有 pending record 的类型注册构建器不同，每次 `property()` 或 `function()` 调用都会立即
 * 写入 module；该构建器没有最终 `commit()` 步骤。
 */
class CAORS_API module_builder final {
public:
  template <typename Property> module_builder& property(std::string_view name, Property* value);

  template <typename Return, typename... Parameters>
  module_builder& function(std::string_view name, Return (*function)(Parameters...));

  template <typename Callable>
    requires(!std::is_pointer_v<std::decay_t<Callable>> &&
             requires { typename detail::callable_signature_t<std::decay_t<Callable>>; })
  module_builder& function(std::string_view name, Callable&& callable);

  [[nodiscard]] error result() const noexcept { return status_; }
  [[nodiscard]] bool succeeded() const noexcept { return status_.ok(); }

private:
  [[nodiscard]] error add_property(detail::property_record property);
  [[nodiscard]] error add_method(detail::method_record method);
  friend class registry_builder;
  module_builder(const std::shared_ptr<registry>& target, std::string_view text);
  [[nodiscard]] std::shared_ptr<registry> writable_registry();

  std::weak_ptr<registry> registry_;
  detail::module_record* module_ = nullptr;
  error status_{};
};

} // namespace caors::meta

#include "caors/meta/detail/module/builder.h"
