// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/cap/representation/model.h"
#include "caors/meta/registry_builder.h"
#include "caors/serialization/metadata.h"

#include <memory>
#include <optional>

namespace caors::tests::serialization {

// 本组配置持久化独占整数的值，空指针对应 null。该约定仅在调用方选定的注册代生效。
struct owned_int_representation {
  static constexpr bool enabled = true;
  using value_type = std::unique_ptr<int>;
  using representation_type = std::optional<int>;
  static representation_type to_representation(const value_type& value) {
    return value ? representation_type{*value} : std::nullopt;
  }
  static value_type from_representation(const representation_type& value) {
    return value ? std::make_unique<int>(*value) : nullptr;
  }
};

inline error register_owned_int(meta::registry_builder& types) {
  using contract = meta::cap::representation;
  return types
      .type<std::unique_ptr<int>>(
          caors::stable_type_id::literal("94a44689-bd7f-48c1-93b8-c3e43bd79b7b"))
      .capability(meta::cap::model<contract, owned_int_representation>::make())
      .metadata(caors::serialization::use_capability<contract>{})
      .commit();
}

} // namespace caors::tests::serialization
