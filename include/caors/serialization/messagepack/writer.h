// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/serialization/detail/direct_writer.h"
#include "caors/serialization/messagepack/field_writer.h"

namespace caors::serialization::messagepack {

/** @brief 将冻结计划的普通记录、位置序列和标量直接写入 MessagePack。 */
class writer final : public detail::direct_writer<field_writer> {
public:
  explicit writer(caors::memory::memory_resource* scratch = nullptr)
      : direct_writer(scratch, scratch) {}
  explicit writer(byte_buffer& output, caors::memory::memory_resource* scratch = nullptr)
      : direct_writer(scratch, output, scratch) {}
  [[nodiscard]] const byte_buffer& bytes() const noexcept { return backend_.bytes(); }
};

} // namespace caors::serialization::messagepack
