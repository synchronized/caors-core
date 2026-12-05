// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include <cstddef>
#include <new>

namespace caors::detail {

// 进程级基础表及其后端在静态析构期间仍可首次使用，不能登记退出析构函数。
template <typename T> T& process_lifetime_instance() {
  alignas(T) static std::byte storage[sizeof(T)];
  static T* const instance = ::new (static_cast<void*>(storage)) T{};
  return *instance;
}

} // namespace caors::detail
