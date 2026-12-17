// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/data/value.h"

#include <utility>
#include <variant>

namespace caors::serialization::detail {
using value_container = std::variant<caors::value_record, caors::value_sequence, caors::value_map,
                                     caors::tagged_value, caors::value_set>;

// 子节点全部读入后，使用值工厂统一校验并发布不可变节点。
inline result<caors::value> finish_container(value_container& data) {
  if (auto* record = std::get_if<caors::value_record>(&data))
    return caors::value::record(record->type, record->fields);
  if (auto* seq = std::get_if<caors::value_sequence>(&data))
    return caors::value::sequence(seq->mode, seq->elements);
  if (auto* map = std::get_if<caors::value_map>(&data))
    return caors::value::map(map->entries);
  if (auto* set = std::get_if<caors::value_set>(&data))
    return caors::value::set(set->elements);
  auto& tagged = std::get<caors::tagged_value>(data);
  return caors::value::tagged(tagged.tag, std::move(tagged.content));
}
} // namespace caors::serialization::detail
