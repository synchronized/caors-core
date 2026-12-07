// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/runtime/string_name.h"

namespace caors::meta::detail {

// 保留注册草稿的首个错误。调用方仅在 status 成功时发布记录。
inline string_name registration_name(std::string_view text, error& status) {
  if (status)
    return {};
  auto name = string_name::try_intern(text);
  if (!name) {
    status = name.error();
    return {};
  }
  return *name;
}

} // namespace caors::meta::detail
