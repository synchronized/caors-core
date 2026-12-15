// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/detail/overload_set_record.h"
#include "caors/meta/detail/type/type_record.h"

#include <algorithm>
#include <utility>

namespace caors::meta::detail {

// 调用方先按自己的注册接口报告无效方法。成功后返回下标，供注册代理跨扩容定位重载。
[[nodiscard]] inline std::optional<method_position>
register_overload(caors::vector<overload_set_record>& groups, method_record&& method) {
  const auto group = std::ranges::find(groups, method.name, &overload_set_record::name);
  if (group != groups.end()) {
    const auto index = group->add_overload(std::move(method));
    if (!index)
      return std::nullopt;
    return method_position{static_cast<std::size_t>(group - groups.begin()), *index};
  }

  overload_set_record new_group{method.name, groups.get_allocator().resource()};
  const auto index = new_group.add_overload(std::move(method));
  if (!index)
    return std::nullopt;
  groups.push_back(std::move(new_group));
  return method_position{groups.size() - 1, *index};
}

} // namespace caors::meta::detail
