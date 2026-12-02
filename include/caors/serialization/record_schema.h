// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/core/value/value.h"

#include <optional>

namespace caors::serialization {
/** @brief 位置序列的元素契约。元素可为标量、二进制或通过 GUID 引用的具名记录。 */
struct sequence_element_schema {
  core::value_kind kind;
  base::guid record_type{};
  bool operator==(const sequence_element_schema&) const = default;
};

/** @brief 离线字段契约。record 用 record_type 引用具名记录，sequence 用 element 描述位置序列元素。
 */
struct record_field_schema {
  base::string name;
  core::value_kind kind;
  bool required = false;
  base::guid record_type{};
  std::optional<sequence_element_schema> element{};
};

/** @brief 一份具名记录的局部版本。字段的存在要求与值的种类分别描述。 */
struct record_schema {
  base::guid type;
  std::uint32_t version;
  base::vector<record_field_schema> fields;
};
} // namespace caors::serialization
