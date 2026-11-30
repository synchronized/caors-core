// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "registry.h"

namespace identity_probe {

registration intern(const char* key, std::size_t length, descriptor spec) {
  if (!key)
    return {0, status::invalid};
  // 身份保留到进程结束，其他静态对象析构时仍可查询；由宿主保活此 Runtime 的代码。
  static registry* const table = new registry(std::pmr::new_delete_resource());
  return table->insert({key, length}, spec);
}

} // namespace identity_probe
