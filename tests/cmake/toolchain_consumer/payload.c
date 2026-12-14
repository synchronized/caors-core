// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 保留运行时下标访问，使插桩依赖能在最终链接时被验证。
int sample_value(int index) {
  const int values[] = {11, 42};
  return values[index];
}
