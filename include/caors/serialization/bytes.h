// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors
#pragma once
#include "caors/base/result.h"
#include "caors/core/byte_buffer.h"
#include "caors/memory/resource/default_resource.h"
#include <cstddef>
namespace caors::serialization {
/** @brief 序列化编码的拥有式字节结果；不包含文件或流语义。 */
using core::byte_buffer;
/** @brief 编码操作返回的字节结果。 */
using byte_buffer_result = result<byte_buffer>;
/** @brief 使用指定分配器构造编码缓冲区。 */
[[nodiscard]] inline byte_buffer
make_byte_buffer(caors::memory::memory_resource* resource = nullptr) {
  return byte_buffer{resource ? *resource : memory::default_resource()};
}
}
