// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/registration.h"
#include "fixture.h"

namespace {
struct failed_draft_type {};
}

extern "C" bool register_fixture_types(caors::meta::registry& draft, module_observation&) {
  (void)caors::meta::registration::type_<failed_draft_type>(draft, "caors.test.plugin.failed_draft")
      .commit();
  // 模拟成功写入一项后，模块的后续初始化失败。
  return false;
}
