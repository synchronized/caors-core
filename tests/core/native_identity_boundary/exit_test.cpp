// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "identity.h"

#include <cstdlib>

namespace {
struct first {};
struct late {};
caors::type_id initial;

void check_at_exit() {
  // 首次查询新的类型，确保退出期间仍能访问并写入身份表。
  const auto second = caors::type_id_of<late>();
  if (!second || initial == second || initial != caors::type_id_of<first>())
    std::_Exit(EXIT_FAILURE);
}
} // namespace

int main() {
  // 先登记回调，再首次使用表。可执行程序在静态或共享构建下均持有 Runtime 至回调结束。
  if (std::atexit(&check_at_exit) != 0)
    return EXIT_FAILURE;
  initial = caors::type_id_of<first>();
  return initial ? EXIT_SUCCESS : EXIT_FAILURE;
}
