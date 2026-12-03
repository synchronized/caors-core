// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/serialization/messagepack/value.h"
#include "caors/serialization/plan_set.h"

namespace caors::serialization::messagepack {

/** @brief 按同一冻结契约建立 MessagePack 逻辑根，借用与资源约束同 json::open_reader。 */
[[nodiscard]] CAORS_API result<std::unique_ptr<reader>, plan_error>
open_reader(const plan& compiled, std::span<const std::byte> bytes, execution_options options = {});

/** @brief 按冻结计划编码普通配置，返回独立持有的 MessagePack 字节。 */
[[nodiscard]] CAORS_API result<byte_buffer, plan_error>
encode(const plan& compiled, meta::const_any_ref root, execution_options options = {});

/** @brief 从单个完整 MessagePack 根值原地恢复配置；解析或预检失败时保留目标。 */
[[nodiscard]] CAORS_API result<void, plan_error> restore_into(const plan& compiled,
                                                              const meta::any_ref& target,
                                                              std::span<const std::byte> bytes,
                                                              execution_options options = {});

/** @brief 按冻结根的原生类型写出 MessagePack，字段绑定来自计划所属注册代。 */
template <typename T>
[[nodiscard]] result<byte_buffer, plan_error> encode(const plan& compiled, const T& host,
                                                     execution_options options = {})
  requires(requires { meta::make_any_ref(compiled.root_type(), host); })
{
  return encode(compiled, meta::make_any_ref(compiled.root_type(), host), options);
}

/** @brief 按冻结根的原生类型读取 MessagePack，字段绑定来自计划所属注册代。 */
template <typename T>
[[nodiscard]] result<void, plan_error> restore_into(const plan& compiled, T& host,
                                                    std::span<const std::byte> input,
                                                    execution_options options = {})
  requires(!std::is_const_v<T> && requires { meta::make_any_ref(compiled.root_type(), host); })
{
  return restore_into(compiled, meta::make_any_ref(compiled.root_type(), host), input, options);
}

} // namespace caors::serialization::messagepack
