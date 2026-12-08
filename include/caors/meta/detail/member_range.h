// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/type.h"

#include <concepts>
#include <ranges>

namespace caors::meta::detail {

CAORS_API construction project_member(type owner, const construction_data* first,
                                      std::size_t i) noexcept;
CAORS_API type project_member(type owner, const parent_cast_ops* first, std::size_t i);
CAORS_API property project_member(type owner, const property_data* first, std::size_t i) noexcept;
CAORS_API overload_set project_member(type owner, const overload_set_data* first,
                                    std::size_t i) noexcept;

CAORS_API nested_type project_member(type owner, const nested_type_data* first, std::size_t i);

// 索引投影在库内生成公开句柄，调用方无需看到内部记录的大小和布局。
template <typename Member, typename Record> struct member_projection {
  type owner{};
  const Record* first = nullptr;
  Member operator()(std::size_t i) const noexcept(noexcept(project_member(owner, first, i))) {
    return project_member(owner, first, i);
  }
};

template <typename Member, typename Record>
class member_range final
    : public std::ranges::transform_view<std::ranges::iota_view<std::size_t, std::size_t>,
                                         member_projection<Member, Record>> {
  using base = std::ranges::transform_view<std::ranges::iota_view<std::size_t, std::size_t>,
                                           member_projection<Member, Record>>;
  friend class meta::type;
  friend class meta::module;
  friend class meta::overload_set;
  member_range(std::size_t count, member_projection<Member, Record> projection) noexcept
      : base(std::views::iota(std::size_t{}, count), projection) {}
  member_range(type owner, std::span<const Record> records) noexcept
      : base(std::views::iota(std::size_t{}, records.size()), {owner, records.data()}) {}

public:
  member_range() = default;
  /** @brief 按位置借用成员，越界时返回无效句柄。 */
  [[nodiscard]] Member at(std::size_t i) const
      noexcept(noexcept(member_projection<Member, Record>{}(i)))
      requires std::default_initializable<Member> {
    return i < this->size() ? (*this)[static_cast<std::ptrdiff_t>(i)] : Member{};
  }
};

} // namespace caors::meta::detail
