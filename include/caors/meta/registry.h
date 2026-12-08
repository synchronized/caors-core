// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/export.h"
#include "caors/identity/type_id.h"
#include "caors/meta/error.h"
#include "caors/meta/type.h"

#include <cstddef>
#include <string_view>

namespace caors::meta::detail {

class registry_state;
class registry_access;
class pending_type;

} // namespace caors::meta::detail

namespace caors::meta::registration {

template <typename T> class enum_builder;
template <typename T> class type_builder;

} // namespace caors::meta::registration

namespace caors::meta {

/** @brief registry 创建选项。 */
struct registry_options {
  /** @brief registry 内部状态使用的资源；为空时使用 CAORS process/library 资源。 */
  memory::memory_resource* internal_resource = nullptr;
};

/**
 * @brief 类型元数据注册表。
 *
 * `meta::registry` 以 `type_id` 为 key，先注册内部基础类型数据，再按类型挂载父类、
 * 反射描述、序列化描述等扩展数据。宿主持有注册表并将其传给注册和查询操作。
 * 借用该注册表的类型、属性和方法视图仅在实例存活期间有效。
 */
class CAORS_API registry final {
public:
  registry();
  explicit registry(registry_options options);
  ~registry();

  registry(const registry&) = delete;
  registry& operator=(const registry&) = delete;

  /** @brief 校验并冻结注册表。成功后重复调用仍成功，后续登记返回 registration_errc::frozen。 */
  [[nodiscard]] error freeze();
  /** @brief 校验当前已登记的数据；校验后仍可向尚未冻结的注册表追加登记。 */
  [[nodiscard]] error validate() const;
  /** @brief 查询 registry 是否已经冻结。 */
  [[nodiscard]] bool frozen() const noexcept;

  [[nodiscard]] bool contains(type_id id) const;
  /** @brief 按 C++ 类型查询登记记录。未登记时返回空视图。 */
  template <typename T> [[nodiscard]] type find_type() const {
    const type_id id = type_id_of<T>();
    return id ? find_type(id) : type{};
  }

  /** @brief 按运行期 ID 查询登记记录。未命中时返回空视图。 */
  [[nodiscard]] type find_type(type_id id) const;
  /** @brief 按稳定 GUID 查询登记记录。未命中时返回空视图。 */
  [[nodiscard]] type find_type(caors::guid guid) const;
  /** @brief 按名称查询登记记录。未知名称返回空视图，也不会被驻留。 */
  [[nodiscard]] type find_type(std::string_view name) const;
  /** @brief 按驻留名称查询登记记录。未命中时返回空视图。 */
  [[nodiscard]] type find_type(string_name name) const;
  [[nodiscard]] bool is_a(type_id id, type_id base_id) const;
  [[nodiscard]] const void* upcast(type_id id, type_id base_id, const void* value) const;
  [[nodiscard]] void* upcast(type_id id, type_id base_id, void* value) const;
  [[nodiscard]] std::size_t size() const noexcept;
  /** @brief 返回 registry 内部长期数据使用的资源。 */
  [[nodiscard]] memory::memory_resource* internal_resource() const noexcept;

private:
  template <typename T> friend class ::caors::meta::registration::enum_builder;
  template <typename T> friend class ::caors::meta::registration::type_builder;
  friend class detail::registry_access;
  friend class registry_builder;

  [[nodiscard]] error validate_type(const detail::pending_type& pending) const;
  // 直接提交时检查依赖，构建器分阶段登记的依赖在 build() 时统一检查。
  [[nodiscard]] error commit_type(detail::pending_type pending);
  [[nodiscard]] error stage_type(detail::pending_type& pending);
  memory::memory_resource* state_resource_ = nullptr;
  detail::registry_state* state_ = nullptr;
};

namespace detail {

/** @brief registry 内部写入入口。公开代码应使用 registration/meta type API。 */
class registry_access final {
public:
  [[nodiscard]] static registry_state* state(registry& registry) noexcept {
    return registry.state_;
  }

  [[nodiscard]] static const registry_state* state(const registry& registry) noexcept {
    return registry.state_;
  }

  [[nodiscard]] static memory::memory_resource* state_resource(registry& registry) noexcept {
    return registry.state_resource_;
  }
};

} // namespace detail

} // namespace caors::meta
