// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/heap.h"

namespace p01 {
unsigned host_calls() noexcept;
}

extern "C" void* plugin_create(bool fail) noexcept;
extern "C" void plugin_destroy(void* handle) noexcept;
extern "C" bool plugin_valid(void* handle) noexcept;
extern "C" bool plugin_counts_match(unsigned completed) noexcept;

int main() {
  const auto before = caors::base::statistics({});
  const auto calls = p01::host_calls();
  void* handle = plugin_create(false);
  if (!handle)
    return 1;
  const bool valid = plugin_valid(handle);
  plugin_destroy(handle);
  if (!valid || !plugin_counts_match(1))
    return 2;
  const auto after = caors::base::statistics({});
  if (calls != p01::host_calls() || before.allocation_count != after.allocation_count ||
      before.deallocation_count != after.deallocation_count)
    return 3;

  // 构造函数在成员分配之后失败，已构造成员和对象原始存储都须由插件收回。
  if (plugin_create(true) || !plugin_counts_match(1))
    return 4;
}
