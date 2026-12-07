// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/containers/string.h"
#include "caors/serialization/detail/direct_writer.h"
#include "caors/serialization/json/field_writer.h"

namespace caors::serialization::json {

/** @brief 将冻结计划的普通记录、位置序列和标量直接写入 JSON。 */
class writer final : public detail::direct_writer<field_writer> {
public:
  explicit writer(options options = {}, caors::memory::memory_resource* scratch = nullptr)
      : direct_writer(scratch, options, scratch) {}
  explicit writer(containers::string& output, options options = {},
                  caors::memory::memory_resource* scratch = nullptr)
      : direct_writer(scratch, output, options, scratch) {}
  [[nodiscard]] const containers::string& text() const noexcept { return backend_.text(); }
};

} // namespace caors::serialization::json
