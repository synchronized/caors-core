// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/serialization/data_schema.h"

namespace caors::serialization::detail {
using decode_segments = containers::vector<containers::string>;

// 只在 Plan 请求诊断且解码失败时收集路径，随递归返回先记叶节点。
struct decode_path {
  decode_segments* segments{};
  bool field(std::string_view name) const {
    if (segments)
      segments->emplace_back(name);
    return false;
  }
  bool index(std::size_t i) const {
    if (segments)
      segments->emplace_back(std::to_string(i));
    return false;
  }
  bool entry(std::size_t i, bool key) const {
    field(key ? "key" : "value");
    return index(i);
  }
  bool branch(const caors::value_tag& tag) const {
    if (const auto* scoped = std::get_if<caors::scoped_tag>(&tag))
      return index(scoped->id);
    return field("$value");
  }
};

result<caors::value, value_format_error> decode_document(const data_schema&, std::string_view,
                                                        value_format_limits, decode_path);
result<caors::value, value_format_error>
decode_document(const data_schema&, std::span<const std::byte>, value_format_limits, decode_path);
} // namespace caors::serialization::detail
