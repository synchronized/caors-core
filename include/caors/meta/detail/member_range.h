// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/type.h"

#include <concepts>
#include <ranges>

namespace caors::meta::detail {

CAORS_API type project_member(type owner, const base_record* first, std::size_t i);
CAORS_API property project_member(type owner, const property_record* first, std::size_t i) noexcept;
CAORS_API overloads project_member(type owner, const overloads_record* first,
                                   std::size_t i) noexcept;

CAORS_API nested_type project_member(type owner, const nested_type_record* first, std::size_t i);

// 索引投影在库内生成公开句柄，调用方无需看到内部记录的大小和布局。
template <typename Member, typename Record> struct member_projection {
  type owner{};
  const Record* first = nullptr;
  Member operator()(std::size_t i) const noexcept(noexcept(project_member(owner, first, i))) {
    return project_member(owner, first, i);
  }
};

template <typename Record> struct indexed_member;
CAORS_API property project_member(type owner,
                                  const indexed_member<property_record>& entry) noexcept;
CAORS_API overloads project_member(type owner,
                                   const indexed_member<overloads_record>& entry) noexcept;

// 本地范围直接读取连续记录，含继承成员的范围借用冻结时生成的枚举顺序。
template <typename Member, typename Record>
  requires(std::same_as<Record, property_record> || std::same_as<Record, overloads_record>)
struct member_projection<Member, Record> {
  type owner{};
  const Record* first = nullptr;
  const indexed_member<Record>* const* order = nullptr;
  Member operator()(std::size_t i) const noexcept {
    return order ? project_member(owner, *order[i]) : project_member(owner, first, i);
  }
};

template <typename Member, typename Record>
class member_range
    : public std::ranges::transform_view<std::ranges::iota_view<std::size_t, std::size_t>,
                                         member_projection<Member, Record>> {
  using base = std::ranges::transform_view<std::ranges::iota_view<std::size_t, std::size_t>,
                                           member_projection<Member, Record>>;
  friend class meta::construction_range;
  friend class meta::type;
  friend class meta::declared_members;
  friend class meta::module;
  friend class meta::overloads;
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
