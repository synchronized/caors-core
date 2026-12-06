// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/heap.h"

#include <new>

// 模拟插件自己编译的 C++ 分配；通过可观察的间接调用保留实际符号解析路径。
extern "C" void plugin_cpp_pair() {
  using allocate_fn = void* (*)(std::size_t);
  using release_fn = void (*)(void*) noexcept;
  allocate_fn volatile allocate = static_cast<allocate_fn>(&::operator new);
  release_fn volatile release = static_cast<release_fn>(&::operator delete);
  release(allocate(37));
}

extern "C" void plugin_caors_pair() {
  void* ptr = caors::base::allocate(37);
  caors::base::deallocate(ptr);
}
