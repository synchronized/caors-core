// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/stable_type_id.h"
#include "caors/serialization/cap/codec.h"

#include <array>

namespace caors::serialization::cap::detail {
/** @brief 按既有 GUID 逻辑标量保存持久类型身份。nil 往返保留，不解析或加载原生类型。 */
template <> struct standard_codec<caors::stable_type_id> {
  using id_type = caors::stable_type_id;
  static constexpr bool nullable = false;
  static codec::reference_fields references() { return {}; }
  static data_schema schema() {
    return data_schema::build(std::array<schema_node, 1>{value_kind::guid}).value();
  }
  static error write(writer& out, id_type id) { return out.write_guid(id.value()); }
  static result<id_type> construct(reader_node in) {
    if (auto* id = in.get_if<caors::guid>())
      return id_type{*id};
    return unexpected{error{errc::invalid_argument}};
  }
  static error restore_into(reader_node in, id_type& target) {
    auto id = construct(in);
    if (!id)
      return id.error();
    target = *id;
    return {};
  }
};
} // namespace caors::serialization::cap::detail
