// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_REGISTRY_H_
#define CAORS_META_REGISTRY_H_

#include "caors/base/export.h"
#include "caors/meta/cap/wrapper/std.h"
#include "caors/meta/detail/parent_cast_ops.h"
#include "caors/meta/error.h"
#include "caors/meta/registration.h"
#include "caors/meta/type.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <memory>
#include <mutex>
#include <new>
#include <optional>
#include <string_view>
#include <type_traits>
#include <typeinfo>
#include <utility>

namespace caors::meta {

class registry;

} // namespace caors::meta

namespace caors::meta::detail {

class registry_state;
class registry_access;
class pending_type_record;
class type_record;

} // namespace caors::meta::detail

namespace caors::registration {

template <typename T> class enum_builder;
template <typename T> class type_builder;

} // namespace caors::registration

namespace caors::meta {

/** @brief registry 注册和查询同步策略。 */
enum class registry_management_policy {
  /** @brief 默认策略：注册和查询都由 registry 内部同步，类型提交后不隐式替换。 */
  locked_append_only,
  /** @brief 初始化期可写，冻结后查询走只读优化路径。 */
  frozen_read_optimized,
  /** @brief 调用方自行保证注册与查询之间没有数据竞争。 */
  manual_synchronization,
};

/** @brief registry 创建选项。 */
struct registry_options {
  registry_management_policy management = registry_management_policy::locked_append_only;
  /** @brief registry 内部状态使用的资源；为空时使用 CAORS process/library 资源。 */
  memory::memory_resource* internal_resource = nullptr;
};

/**
 * @brief 类型元数据注册表。
 *
 * `meta::registry` 以 `type_id` 为 key，先注册内部基础类型数据，再按类型挂载父类、
 * 反射描述、序列化描述等扩展数据。普通代码使用默认上下文即可；需要测试隔离、插件隔离或自定义
 * 生命周期时，可以创建独立 registry 并通过 `meta::context` 显式传递。
 */
class CAORS_API registry final {
public:
  [[nodiscard]] static registry& instance() noexcept;

  registry();
  explicit registry(registry_options options);
  ~registry();

  registry(const registry&) = delete;
  registry& operator=(const registry&) = delete;

  [[nodiscard]] error add_registration(registration_fn fn);
  [[nodiscard]] error run_registrations();
  [[nodiscard]] error init();
  /** @brief 执行延迟注册、校验并冻结 registry，冻结后 写入返回
   * `registration_errc::frozen`。 */
  [[nodiscard]] error freeze();
  [[nodiscard]] error validate() const;
  /** @brief 查询 registry 是否已经冻结。 */
  [[nodiscard]] bool frozen() const noexcept;

  [[nodiscard]] bool contains(type_id id) const;
  template <typename T> [[nodiscard]] type find_type() const;

  [[nodiscard]] type find_type(type_id id) const;
  [[nodiscard]] type find_type(caors::guid guid) const;
  [[nodiscard]] type find_type(const std::type_info& info) const;
  [[nodiscard]] type find_type(std::string_view name) const;
  [[nodiscard]] type find_type(string_name name) const;
  [[nodiscard]] bool is_a(type_id id, type_id base_id) const;
  [[nodiscard]] const void* upcast(type_id id, type_id base_id, const void* value) const;
  [[nodiscard]] void* upcast(type_id id, type_id base_id, void* value) const;
  [[nodiscard]] std::size_t size() const noexcept;
  /** @brief 返回 registry 的管理策略。 */
  [[nodiscard]] registry_management_policy management_policy() const noexcept;
  /** @brief 返回 registry 内部长期数据使用的资源。 */
  [[nodiscard]] memory::memory_resource* internal_resource() const noexcept;

private:
  template <typename T> friend class ::caors::registration::enum_builder;
  template <typename T> friend class ::caors::registration::type_builder;
  friend class detail::registry_access;
  friend class registry_builder;

  [[nodiscard]] error register_type(type_id id, string_name name, caors::guid guid,
                                    type_id parent_id);
  [[nodiscard]] error validate_type(const detail::pending_type_record& pending,
                                    const std::type_info& cpp_type) const;
  [[nodiscard]] error commit_type(detail::pending_type_record pending,
                                  const std::type_info& cpp_type);
  template <typename T>
  [[nodiscard]] error register_type_for(string_name name, caors::guid guid = caors::guid::nil(),
                                        type_id parent_id = type_id::invalid());
  [[nodiscard]] error ensure_static_type_record(const detail::type_record& fallback);
  [[nodiscard]] error set_type_guid(type_id id, caors::guid guid);
  [[nodiscard]] error set_type_parent(type_id id, type_id parent_id);
  [[nodiscard]] error set_type_parent(type_id id, type_id parent_id, detail::parent_cast_ops cast);
  template <typename Child, typename Parent> [[nodiscard]] error set_type_parent_for();

  [[nodiscard]] error register_cpp_type_info(const std::type_info& info, type_id id);

  memory::memory_resource* state_resource_ = nullptr;
  registry_options options_{};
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

/** @brief 获取进程内全局类型元数据注册表。 */
[[nodiscard]] CAORS_API registry& get_registry() noexcept;

} // namespace caors::meta

#include "caors/meta/detail/registry_templates.h"

#endif
