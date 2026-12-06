// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "../../core/native_identity_boundary/identity.h"
#include "plugin_export.h"

namespace {
// 每个插件分别编译这个翻译单元，局部类型在语言层有各自的身份。
struct local_state {};
} // namespace

extern "C" P03_EXPORT std::uint64_t P03_QUERY(bool shared) {
  if (shared)
    return caors::type_id_of<const identity_probe::shared_value&>().value();
  return caors::type_id_of<local_state>().value();
}
