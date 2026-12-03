// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/serialization/bytes.h"
#include "caors/serialization/plan_set.h"

namespace caors::serialization {
/** @brief 解析完整 JSON 并建立可重复读取的逻辑根。结果独立于输入和计划，节点借用 Reader。
 * 自定义结果资源须活到 Reader 销毁。 */
[[nodiscard]] CAORS_API result<std::unique_ptr<reader>, plan_error>
open_json_reader(const plan& compiled, std::string_view text, execution_options options = {});
/** @brief 按同一冻结契约建立 MessagePack 逻辑根，借用与资源约束同 open_json_reader。 */
[[nodiscard]] CAORS_API result<std::unique_ptr<reader>, plan_error>
open_messagepack_reader(const plan& compiled, std::span<const std::byte> bytes,
                        execution_options options = {});

/** @brief 用冻结计划写出普通配置 JSON，返回的文本拥有其数据。 */
[[nodiscard]] CAORS_API result<base::string, plan_error>
to_json(const plan& compiled, meta::const_any_ref host, execution_options options = {});

/** @brief 按冻结计划读取普通配置 JSON。解析或预检失败时保留宿主原值。 */
[[nodiscard]] CAORS_API result<void, plan_error> read_json_from(const plan& compiled,
                                                                const meta::any_ref& host,
                                                                std::string_view text,
                                                                execution_options options = {});

/** @brief 按冻结计划编码普通配置，返回独立持有的 MessagePack 字节。 */
[[nodiscard]] CAORS_API result<byte_buffer, plan_error>
to_messagepack(const plan& compiled, meta::const_any_ref root, execution_options options = {});

/** @brief 从单个完整 MessagePack 根值原地恢复配置；解析或预检失败时保留目标。 */
[[nodiscard]] CAORS_API result<void, plan_error>
read_messagepack_from(const plan& compiled, const meta::any_ref& target,
                      std::span<const std::byte> bytes, execution_options options = {});

/** @brief 按冻结根的原生类型写出 JSON，字段绑定来自计划所属注册代。 */
template <typename T>
[[nodiscard]] result<base::string, plan_error> to_json(const plan& compiled, const T& host,
                                                       execution_options options = {})
  requires(requires { meta::make_any_ref(compiled.root_type(), host); })
{
  return to_json(compiled, meta::make_any_ref(compiled.root_type(), host), options);
}

/** @brief 按冻结根的原生类型读取 JSON，字段绑定来自计划所属注册代。 */
template <typename T>
[[nodiscard]] result<void, plan_error> read_json_from(const plan& compiled, T& host,
                                                      std::string_view input,
                                                      execution_options options = {})
  requires(!std::is_const_v<T> && requires { meta::make_any_ref(compiled.root_type(), host); })
{
  return read_json_from(compiled, meta::make_any_ref(compiled.root_type(), host), input, options);
}

/** @brief 按冻结根的原生类型写出 MessagePack，字段绑定来自计划所属注册代。 */
template <typename T>
[[nodiscard]] result<byte_buffer, plan_error> to_messagepack(const plan& compiled, const T& host,
                                                             execution_options options = {})
  requires(requires { meta::make_any_ref(compiled.root_type(), host); })
{
  return to_messagepack(compiled, meta::make_any_ref(compiled.root_type(), host), options);
}

/** @brief 按冻结根的原生类型读取 MessagePack，字段绑定来自计划所属注册代。 */
template <typename T>
[[nodiscard]] result<void, plan_error> read_messagepack_from(const plan& compiled, T& host,
                                                             std::span<const std::byte> input,
                                                             execution_options options = {})
  requires(!std::is_const_v<T> && requires { meta::make_any_ref(compiled.root_type(), host); })
{
  return read_messagepack_from(compiled, meta::make_any_ref(compiled.root_type(), host), input,
                               options);
}
} // namespace caors::serialization
