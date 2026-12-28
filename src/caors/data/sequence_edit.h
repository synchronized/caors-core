// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/data/value.h"

namespace caors::detail {
// 仅在需要写入时展开为统一的可编辑条目，避免只读访问依赖具体存储。
inline caors::vector<sequence_element> copy_sequence_entries(const value_sequence& seq) {
  caors::vector<sequence_element> entries;
  entries.reserve(seq.size());
  for (std::size_t i = 0; i < seq.size(); ++i)
    entries.push_back({*seq.identity_at(i), seq[i]});
  return entries;
}
} // namespace caors::detail
