// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/containers/string.h"
#include "caors/serialization/json/value.h"
#include "caors/serialization/plan_set.h"

namespace caors::serialization::json {

/** @brief 解析完整 JSON 并建立可重复读取的逻辑根。结果独立于输入和计划，节点借用 Reader。
 * 自定义结果资源须活到 Reader 销毁。 */
[[nodiscard]] CAORS_API result<std::unique_ptr<reader>, plan_error>
open_reader(const plan& compiled, std::string_view text, execution_options options = {});

/** @brief 用冻结计划写出普通配置 JSON，返回的文本拥有其数据。 */
[[nodiscard]] CAORS_API result<containers::string, plan_error>
encode(const plan& compiled, meta::const_any_ref host, execution_options options = {});

/** @brief 按冻结计划读取普通配置 JSON。解析或预检失败时保留宿主原值。 */
[[nodiscard]] CAORS_API result<void, plan_error> restore_into(const plan& compiled,
                                                              const meta::any_ref& host,
                                                              std::string_view text,
                                                              execution_options options = {});

/** @brief 按冻结根的原生类型写出 JSON，字段绑定来自计划所属注册代。 */
template <typename T>
[[nodiscard]] result<containers::string, plan_error> encode(const plan& compiled, const T& host,
                                                            execution_options options = {})
  requires(requires { meta::make_any_ref(compiled.root_type(), host); })
{
  return encode(compiled, meta::make_any_ref(compiled.root_type(), host), options);
}

/** @brief 按冻结根的原生类型读取 JSON，字段绑定来自计划所属注册代。 */
template <typename T>
[[nodiscard]] result<void, plan_error>
restore_into(const plan& compiled, T& host, std::string_view input, execution_options options = {})
  requires(!std::is_const_v<T> && requires { meta::make_any_ref(compiled.root_type(), host); })
{
  return restore_into(compiled, meta::make_any_ref(compiled.root_type(), host), input, options);
}

} // namespace caors::serialization::json
