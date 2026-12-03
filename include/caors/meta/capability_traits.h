// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAPABILITY_TRAITS_H_
#define CAORS_META_CAPABILITY_TRAITS_H_

#include "caors/base/export.h"
#include "caors/base/guid.h"
#include "caors/meta/cap/access.h"
#include "caors/meta/cap/identity.h"

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <type_traits>

namespace caors::meta {

class type;

namespace detail {

[[nodiscard]] CAORS_API const void* find_type_capability(const meta::type& type,
                                                         capability_key key) noexcept;

} // namespace detail

/** @brief 能力类型的可选稳定描述信息。 */
struct capability_info {
  capability_key key{};
  std::string_view name{};
  guid stable_guid{};
  std::uint32_t version = 0;

  [[nodiscard]] bool valid() const noexcept { return static_cast<bool>(key); }
  [[nodiscard]] bool named() const noexcept { return !name.empty(); }
};

/**
 * @brief 能力类型的描述信息扩展点。
 *
 * `capability_key` 仍是当前进程内的快速查询 key；`name`、`stable_guid` 和 `version` 用于诊断、
 * 插件协议和未来跨模块协商。默认表示该能力没有稳定描述信息。
 */
template <typename Capability> struct capability_traits {
  static constexpr std::string_view name{};
  static constexpr guid stable_guid{};
  static constexpr std::uint32_t version = 0;
};

namespace detail {

template <typename Capability, typename = void> struct capability_data_type {
  using type = void;
};

template <typename Capability>
struct capability_data_type<
    Capability,
    std::void_t<typename std::remove_cv_t<std::remove_reference_t<Capability>>::data_type>> {
  using type = std::remove_cv_t<std::remove_reference_t<
      typename std::remove_cv_t<std::remove_reference_t<Capability>>::data_type>>;
};

template <typename Capability, typename = void> struct capability_view_type {
  using type = void;
};

template <typename Capability>
  requires(!requires { typename Capability::template view_type<cap::access::read_only>; })
struct capability_view_type<
    Capability,
    std::void_t<typename std::remove_cv_t<std::remove_reference_t<Capability>>::view_type>> {
  using type = std::remove_cv_t<std::remove_reference_t<
      typename std::remove_cv_t<std::remove_reference_t<Capability>>::view_type>>;
};

template <typename Capability, typename = void> struct capability_ops_type {
  using type = void;
};

template <typename Capability>
struct capability_ops_type<
    Capability,
    std::void_t<typename std::remove_cv_t<std::remove_reference_t<Capability>>::ops_type>> {
  using type = std::remove_cv_t<std::remove_reference_t<
      typename std::remove_cv_t<std::remove_reference_t<Capability>>::ops_type>>;
};

template <typename Capability>
inline constexpr bool has_capability_data_type_v =
    !std::is_void_v<typename capability_data_type<Capability>::type>;

template <typename Capability>
inline constexpr bool has_capability_view_type_v =
    !std::is_void_v<typename capability_view_type<Capability>::type>;

template <typename Capability>
inline constexpr bool has_capability_ops_type_v =
    !std::is_void_v<typename capability_ops_type<Capability>::type>;

} // namespace detail

/** @brief 高级 raw ops 查询的存储类型适配。 */
template <typename Capability, typename = void> struct type_capability_traits {
  using capability_type = std::remove_cv_t<std::remove_reference_t<Capability>>;
  using result_type = const capability_type*;

  [[nodiscard]] static result_type get_raw(const type& source) noexcept {
    return static_cast<const capability_type*>(
        detail::find_type_capability(source, capability_key_of<capability_type>()));
  }
};

/** @brief 以旧扩展类型为键登记的配置由注册表持有，raw 查询借用其数据。 */
template <typename Capability>
struct type_capability_traits<Capability,
                              std::enable_if_t<detail::has_capability_data_type_v<Capability> &&
                                               detail::has_capability_view_type_v<Capability>>> {
  using data_type = typename detail::capability_data_type<Capability>::type;

  [[nodiscard]] static const data_type* get_raw(const type& source) noexcept {
    return static_cast<const data_type*>(
        detail::find_type_capability(source, capability_key_of<Capability>()));
  }
};

/** @brief 返回能力类型的查询 key 和可选稳定描述信息。 */
template <typename Capability> [[nodiscard]] capability_info capability_info_of() noexcept {
  using capability_type = std::remove_cv_t<std::remove_reference_t<Capability>>;
  return capability_info{
      capability_key_of<capability_type>(),
      capability_traits<capability_type>::name,
      capability_traits<capability_type>::stable_guid,
      capability_traits<capability_type>::version,
  };
}

} // namespace caors::meta

#endif
