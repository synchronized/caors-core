// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_VALUE_SEQUENCE_VIEW_H_
#define CAORS_META_VALUE_SEQUENCE_VIEW_H_

#include "caors/base/guid.h"
#include "caors/meta/value/fwd.h"

namespace caors::meta {
template <typename, typename> struct capability_bind_traits;

/**
 * @brief 顺序容器运行期视图。
 *
 * `sequence_view` 不拥有容器，只引用 `any` 或 `any_ref`
 * 指向的顺序容器对象。只读视图允许查询和访问元素； 可写视图才允许清空、调整大小和追加元素。
 */
class CAORS_API sequence_view final {
public:
  class CAORS_API iterator final {
  public:
    using iterator_category = std::input_iterator_tag;
    using difference_type = std::ptrdiff_t;
    using value_type = any_ref;
    using reference = any_ref;
    using pointer = void;

    iterator() noexcept = default;

    [[nodiscard]] any_ref operator*() const;

    iterator& operator++() noexcept;
    iterator operator++(int) noexcept;

    friend CAORS_API bool operator==(iterator lhs, iterator rhs) noexcept;
    friend CAORS_API bool operator!=(iterator lhs, iterator rhs) noexcept;

  private:
    friend class sequence_view;

    iterator(const sequence_view* view, std::size_t index) noexcept;

    const sequence_view* view_ = nullptr;
    std::size_t index_ = 0;
  };

  sequence_view() noexcept = default;

  [[nodiscard]] bool valid() const noexcept;
  [[nodiscard]] explicit operator bool() const noexcept { return valid(); }
  [[nodiscard]] bool writable() const noexcept { return valid() && writable_; }
  [[nodiscard]] bool can_read() const noexcept;
  [[nodiscard]] bool read_in_place() const noexcept;
  [[nodiscard]] std::size_t fixed_size() const noexcept;

  /** @brief 查询顺序容器元素的统一 value 类型。 */
  [[nodiscard]] meta::type get_value_type() const noexcept;

  /** @brief 查询顺序容器元素类型，等价于 `get_value_type()`。 */
  [[nodiscard]] meta::type get_element_type() const noexcept { return get_value_type(); }

  /** @brief 获取顺序容器元素数量。 */
  [[nodiscard]] std::optional<std::size_t> size() const;

  [[nodiscard]] iterator begin() const;
  [[nodiscard]] iterator end() const;

  /** @brief 借用可寻址元素。代理元素返回空引用。 */
  [[nodiscard]] any_ref element_ref(std::size_t index) const;

  /** @brief 复制指定元素，支持无地址的代理值。越界或不可复制时返回空值。 */
  [[nodiscard]] any copy_element(std::size_t index, memory_resource* resource = nullptr) const;
  /** @brief 将同类型的值复制到指定元素或代理位置。 */
  [[nodiscard]] bool set_element(std::size_t index, const any& source) const;

  /** @brief 清空顺序容器。 */
  bool clear() const;

  /** @brief 调整顺序容器大小。 */
  bool resize(std::size_t size) const;

  /** @brief 使用指定资源调整顺序容器大小。 */
  bool resize(std::size_t size, memory::memory_resource* resource) const;

  /** @brief 追加一个元素。 */
  bool append_value(const any& value) const;

private:
  friend class any;
  friend class any_ref;
  friend CAORS_API sequence_view make_sequence_view(any_ref source) noexcept;

  friend class sequence_capability;
  friend struct capability_bind_traits<sequence_view, void>;
  sequence_view(meta::type type, const sequence_ops* ops, meta::type element, const void* storage,
                bool writable) noexcept;
  const sequence_ops* ops_ = nullptr;
  meta::type element_{};

  [[nodiscard]] const meta::sequence_ops* data() const noexcept;

  meta::type type_{};
  const void* storage_ = nullptr;
  bool writable_ = false;
};

} // namespace caors::meta

#endif
