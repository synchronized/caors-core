// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "../domain.h"

namespace p03 {
// 每个二进制映像持有自己的域；真实卸载会结束本代域的寿命。
CAORS_LOCAL inline domain& module_domain() {
  static domain current;
  return current;
}
} // namespace p03
