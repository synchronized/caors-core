// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/core/value/value.h"

#include <utility>
#include <variant>

namespace caors::serialization::detail {
using value_container =
    std::variant<core::value_record, core::value_sequence, core::value_map, core::tagged_value>;

// 子节点全部读入后，使用值工厂统一校验并发布不可变节点。
inline result<core::value> finish_container(value_container& data) {
  if (auto* record = std::get_if<core::value_record>(&data))
    return core::value::record(record->type, record->fields);
  if (auto* seq = std::get_if<core::value_sequence>(&data))
    return core::value::sequence(seq->mode, seq->elements);
  if (auto* map = std::get_if<core::value_map>(&data))
    return core::value::map(map->entries);
  auto& tagged = std::get<core::tagged_value>(data);
  return core::value::tagged(tagged.tag, std::move(tagged.content));
}
} // namespace caors::serialization::detail
