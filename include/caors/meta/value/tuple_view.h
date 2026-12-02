// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_VALUE_TUPLE_VIEW_H_
#define CAORS_META_VALUE_TUPLE_VIEW_H_

#include "caors/meta/value/any_ref.h"

namespace caors::meta {

/**
 * @brief tuple-like 运行期视图。
 *
 * `tuple_view` 不拥有 tuple，只引用 `any` 或 `any_ref` 指向的 tuple-like
 * 对象。元素类型可以逐个查询， 元素值通过下标暴露为 `any_ref`。
 */
class CAORS_API tuple_view final {
public:
  tuple_view() noexcept = default;

  [[nodiscard]] bool valid() const noexcept;
  [[nodiscard]] explicit operator bool() const noexcept { return valid(); }
  [[nodiscard]] bool writable() const noexcept { return valid() && host_.writable(); }

  /** @brief 查询 tuple 元素数量。 */
  [[nodiscard]] std::size_t size() const noexcept;

  /** @brief 查询指定元素类型。 */
  [[nodiscard]] std::optional<meta::type> get_element_type(std::size_t index) const noexcept;

  /** @brief 获取指定元素引用。 */
  [[nodiscard]] any_ref element_ref(std::size_t index) const;

  /** @brief 写入指定元素。 */
  bool set_element(std::size_t index, const any& value) const;

private:
  friend CAORS_API tuple_view make_tuple_view(any_ref source) noexcept;
  explicit tuple_view(any_ref host) noexcept : host_(std::move(host)) {}
  any_ref host_{};
};

} // namespace caors::meta

#endif
