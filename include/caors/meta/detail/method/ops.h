// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/containers/vector.h"
#include "caors/meta/call/detail/argument_match.h"
#include "caors/meta/call/invoke_result.h"

#include <optional>

namespace caors::meta::detail {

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
