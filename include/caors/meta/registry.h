// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/export.h"
#include "caors/identity/type_id.h"
#include "caors/meta/error.h"
#include "caors/meta/type.h"

#include <cstddef>
#include <memory>
#include <string_view>

namespace caors::meta::detail {

class registry_state;
template <typename T> class type_draft;
class registry_access;
struct type_record;
struct type_record_deleter;

} // namespace caors::meta::detail

namespace caors::meta {

/** @brief registry 创建选项。 */
struct registry_options {
  /** @brief 资源须覆盖注册代和所有未提交草稿的生存期。为空时使用默认资源。 */
  caors::memory_resource* internal_resource = nullptr;
};

/** @brief 只读注册代。视图借用本代，所有者 registry_ref 须覆盖视图的使用期。 */
class CAORS_API registry final {
public:
  // 仅允许 registry_builder 通过 make_shared 创建候选。
  class construction_key {
    friend class registry_builder;
    construction_key() {}
  };
  explicit registry(construction_key, registry_options options = {});
  ~registry();

  registry(const registry&) = delete;
  registry& operator=(const registry&) = delete;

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
  [[nodiscard]] type find_type(stable_type_id guid) const;
  /** @brief 按名称查询登记记录。未知名称返回空视图，也不会被驻留。 */
  [[nodiscard]] type find_type(std::string_view name) const;
  /** @brief 按驻留名称查询登记记录。未命中时返回空视图。 */
  [[nodiscard]] type find_type(string_name name) const;
  [[nodiscard]] bool is_a(type_id id, type_id base_id) const;
  [[nodiscard]] const void* upcast(type_id id, type_id base_id, const void* value) const;
  [[nodiscard]] void* upcast(type_id id, type_id base_id, void* value) const;
  [[nodiscard]] std::size_t size() const noexcept;
  /** @brief 返回 registry 内部长期数据使用的资源。 */
  [[nodiscard]] caors::memory_resource* internal_resource() const noexcept;

private:
  friend class detail::registry_access;
  friend class registry_builder;
  template <typename T> friend class detail::type_draft;

  [[nodiscard]] error validate_type(const detail::type_record& pending) const;
  [[nodiscard]] error
  stage_type(std::unique_ptr<detail::type_record, detail::type_record_deleter>& pending);
  caors::memory_resource* state_resource_ = nullptr;
  detail::registry_state* state_ = nullptr;
};

namespace detail {

/** @brief registry 内部写入入口。公开登记使用 registry_builder。 */
class registry_access final {
public:
  [[nodiscard]] static registry_state* state(registry& registry) noexcept {
    return registry.state_;
  }

  [[nodiscard]] static const registry_state* state(const registry& registry) noexcept {
    return registry.state_;
  }
};

} // namespace detail

} // namespace caors::meta
