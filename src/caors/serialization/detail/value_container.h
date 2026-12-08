// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/data/value.h"

#include <utility>
#include <variant>

namespace caors::serialization::detail {
using value_container =
    std::variant<data::value_record, data::value_sequence, data::value_map, data::tagged_value>;

// 子节点全部读入后，使用值工厂统一校验并发布不可变节点。
inline result<data::value> finish_container(value_container& data) {
  if (auto* record = std::get_if<data::value_record>(&data))
    return data::value::record(record->type, record->fields);
  if (auto* seq = std::get_if<data::value_sequence>(&data))
    return data::value::sequence(seq->mode, seq->elements);
  if (auto* map = std::get_if<data::value_map>(&data))
    return data::value::map(map->entries);
  auto& tagged = std::get<data::tagged_value>(data);
  return data::value::tagged(tagged.tag, std::move(tagged.content));
}
} // namespace caors::serialization::detail
