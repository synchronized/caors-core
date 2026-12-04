// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/vector.h"
#include "caors/core/delegate.h"
#include "caors/core/value/path.h"
#include "caors/meta/value/key_step.h"
#include "caors/meta/value/value_ref.h"

namespace caors::meta {
using core::identity_step;
using core::index_step;
using core::property_step;
/** @brief 进入当前存在的可空值。 */
struct optional_step {};
/** @brief 进入指定下标的当前分支。 */
struct variant_step {
  std::size_t index;
};
/** @brief 进入匹配预期动态类型的独占对象。 */
struct owned_object_step {
  type_id actual_type;
};
/** @brief 原生位置的显式步骤。属性按名称解析，映射使用同代原生键。 */
using value_step = std::variant<property_step, index_step, identity_step, key_step, optional_step,
                                variant_step, owned_object_step>;
using value_path = base::vector<value_step>;

/** @brief 取得叶位置。中间节点必须能按指定权限借用，叶可以是按值 getter 或只写属性。
 * 根、注册代和中间借用须在使用期间有效；中间元素被替换、销毁或移动后须重新解析。
 * 空路径表示根。路径参数只在调用期间借用。
 */
template <cap::access A = cap::access::read_only>
[[nodiscard]] CAORS_API result<basic_value_ref<A == cap::access::read_write>>
resolve_path(const registry_ref& registry, any_ref root, std::span<const value_step> path);

template <cap::access A = cap::access::read_only>
  requires(A == cap::access::read_only)
[[nodiscard]] result<const_value_ref> resolve_path(const registry_ref& registry, const_any_ref root,
                                                   std::span<const value_step> path) {
  return resolve_path<A>(registry, detail::any_ref_access::read_only(root), path);
}

/** @brief 返回拥有的叶值。中间按值 getter 的结果活到叶值复制完成。 */
[[nodiscard]] CAORS_API result<any> read_path(const registry_ref& registry, const_any_ref root,
                                              std::span<const value_step> path,
                                              memory_resource* resource = nullptr);

namespace detail {
using path_leaf_edit = core::delegate<result<void>(const value_ref&)>;
CAORS_API result<void> edit_path(const registry_ref&, any_ref, std::span<const value_step>,
                                 path_leaf_edit, const any* source_owner, memory_resource*);
}

/** @brief 同步编辑叶值，内层成功后逐层调用需要的 setter。回调不得挂起、保存借用或使祖先失效。
 * 对真实借用的原地编辑和原生 setter 的副作用遵循原生失败语义。
 */
template <typename Edit>
[[nodiscard]] result<void> modify_path(const registry_ref& registry, any_ref root,
                                       std::span<const value_step> path, Edit&& edit,
                                       memory_resource* resource = nullptr) {
  auto apply = [&](const value_ref& leaf) { return leaf.modify(edit, resource); };
  detail::path_leaf_edit callback;
  callback.connect(apply);
  return detail::edit_path(registry, root, path, callback, nullptr, resource);
}

/** @brief 将同代同类型的借用源直接复制到叶位置，可写入只写属性。 */
[[nodiscard]] CAORS_API result<void> set_path(const registry_ref& registry, any_ref root,
                                              std::span<const value_step> path,
                                              const_any_ref source,
                                              memory_resource* resource = nullptr);
/** @brief 优先移动写入，整条路径写回成功后清空候选。原生操作失败时其值可能已经改变。 */
[[nodiscard]] CAORS_API result<void> set_path(const registry_ref& registry, any_ref root,
                                              std::span<const value_step> path, any&& source,
                                              memory_resource* resource = nullptr);
} // namespace caors::meta
