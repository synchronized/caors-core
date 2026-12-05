// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/call/argument.h"

namespace caors::meta::detail {

// 匹配和实调共享同一目的注册代；公开调用选项只描述转换策略。
struct argument_resolution_options : argument_match_options {
  argument_resolution_options(argument_match_options options = {}, const registry* target = nullptr,
                              bool allow_reference_result = true)
      : argument_match_options(options), context(target), allow_reference(allow_reference_result) {}
  const registry* context;
  bool allow_reference;
};

enum class argument_match_rank : unsigned char {
  none,
  conversion,
  exact,
};

} // namespace caors::meta::detail
