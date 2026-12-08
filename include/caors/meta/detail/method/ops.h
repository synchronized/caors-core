// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/containers/vector.h"
#include "caors/meta/call/argument.h"
#include "caors/meta/call/invoke_result.h"

#include <optional>

namespace caors::meta::detail {

// 匹配和实调共享同一目的注册代；公开调用选项只描述转换策略。
struct argument_resolution_options : argument_match_options {
  argument_resolution_options(argument_match_options options = {}, const registry* target = nullptr,
                              bool allow_reference_result = true)
      : argument_match_options(options), context(target), allow_reference(allow_reference_result) {}
  const registry* context;
  bool allow_reference;
};

// 各实参中最低的等级决定整个候选方法的匹配等级。
enum class argument_match_rank : unsigned char {
  none,
  conversion,
  exact,
};


struct method_signature {
  using resolve_type = meta::type (*)(const registry*) noexcept;

  resolve_type owner = nullptr;
  resolve_type result = nullptr;
  invoke_result_kind return_kind = invoke_result_kind::failed;
  bool const_method = false;
  std::span<const parameter_descriptor> parameters{};
  std::span<const resolve_type> parameter_types{};

  [[nodiscard]] std::optional<meta::type>
  parameter_type(std::size_t index, const registry* context = nullptr) const noexcept {
    if (index < parameters.size()) {
      if (auto type = parameter_types[index](context))
        return type;
    }
    return std::nullopt;
  }
};

struct method_ops {
  method_signature signature;
  argument_match_rank (*rank)(std::span<const argument>, argument_resolution_options);
  caors::containers::vector<argument> (*prepare)(std::span<const argument>,
                                                 caors::containers::vector<any>&,
                                                 argument_resolution_options);
  invoke_result (*invoke)(const void*, const registry*, const void*, std::span<const argument>);
};

} // namespace caors::meta::detail
