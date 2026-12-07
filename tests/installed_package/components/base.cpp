// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/result.h"

#ifdef GLM_FORCE_DEPTH_ZERO_TO_ONE
#error "Base 向调用方传播了 GLM 设置"
#endif

int main() {
  caors::result<int> value{42};
  caors::result<int> failure{caors::unexpected{caors::error{caors::errc::invalid_argument}}};
  return value && *value == 42 && !failure &&
                 failure.error().code() == caors::make_error_code(caors::errc::invalid_argument)
             ? 0
             : 1;
}
