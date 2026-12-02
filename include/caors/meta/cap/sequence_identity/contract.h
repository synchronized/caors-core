// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_SEQUENCE_IDENTITY_CONTRACT_H_
#define CAORS_META_CAP_SEQUENCE_IDENTITY_CONTRACT_H_

#include "caors/base/guid.h"
#include "caors/meta/cap/access.h"
#include "caors/meta/cap/binding.h"
#include "caors/meta/cap/sequence/contract.h"
#include <optional>

namespace caors::meta::cap {
/** @brief 稳定元素身份操作。新增元素必须同时提交 GUID 和值。 */
struct sequence_identity_ops {
  bool operator==(const sequence_identity_ops&) const = default;
  base::guid (*identity_at)(const void*, std::size_t) noexcept = nullptr;
  std::optional<std::size_t> (*find_index)(const void*, base::guid) noexcept = nullptr;
  bool (*insert)(void*, std::size_t, base::guid, void*) = nullptr;
};
struct sequence_identity;
/** @brief 按序列和身份两份绑定选择批量安装，GUID 与元素必须一一对应。 */
struct sequence_identity_data {
  using replace_fn = bool (*)(void*, std::span<const base::guid>, std::span<void* const>);
  replace_fn (*select_replace)(const capability_binding<sequence>&,
                               const capability_binding<sequence_identity>&) = nullptr;
  bool operator==(const sequence_identity_data&) const = default;
};
template <typename T> struct sequence_identity_traits;
class sequence_identity_facade;
template <access> class sequence_identity_view;
/** @brief 依赖 sequence 的独立协议。可读身份与可写能力分别查询。 */
struct sequence_identity {
  template <typename T> using traits_type = sequence_identity_traits<T>;
  using ops_type = sequence_identity_ops;
  using data_type = sequence_identity_data;
  using facade_type = sequence_identity_facade;
  template <access A> using view_type = sequence_identity_view<A>;
  static bool validate(const capability_binding<sequence_identity>& b) noexcept {
    return b.ops.identity_at && b.ops.find_index;
  }
};
} // namespace caors::meta::cap

#endif
