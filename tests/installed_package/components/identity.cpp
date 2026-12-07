// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/guid.h"

#ifdef GLM_FORCE_DEPTH_ZERO_TO_ONE
#error "基础组件向调用方传播了 GLM 设置"
#endif

int main() {
  using caors::guid;
  constexpr auto dns = guid::literal("6ba7b810-9dad-11d1-80b4-00c04fd430c8");
  constexpr auto expected = guid::literal("2ed6657d-e927-568b-95e1-2665a8aea6a2");
  return guid::v5(dns, "www.example.com") == expected ? 0 : 1;
}
