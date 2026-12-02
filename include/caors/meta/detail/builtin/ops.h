// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_DETAIL_BUILTIN_OPS_H_
#define CAORS_META_DETAIL_BUILTIN_OPS_H_

#include "caors/base/type_id.h"
#include "caors/meta/type_ops.h"

#include <type_traits>
#include <variant>

namespace caors::meta {

namespace detail {

class type_record;
struct wrapper_storage;
struct sequence_storage;
struct keyed_storage;
struct pair_storage;
struct tuple_storage;

template <typename T> [[nodiscard]] const type_record* static_type_record_ptr_of() noexcept;
template <typename T> [[nodiscard]] type_id static_type_id() noexcept {
  return runtime_type_of<std::remove_cv_t<std::remove_reference_t<T>>>();
}

/** @brief 类型的内置互斥运行期函数表。 */
using builtin_ops = std::variant<std::monostate, const meta::scalar_ops*, const wrapper_storage*,
                                 const sequence_storage*, const keyed_storage*, const pair_storage*,
                                 const tuple_storage*>;

} // namespace detail

} // namespace caors::meta

#endif
