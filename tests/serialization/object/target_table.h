// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "serialization_test_support.h"

#include <type_traits>
#include <unordered_map>

namespace caors::tests::serialization {

using persistent_target_table = std::unordered_map<guid, object_ptr_target, guid_hash>;
using runtime_target_table = std::unordered_map<object_id, object_ptr_target>;

inline guid target_key(const caors::serialization::external_ref& ref, std::type_identity<guid>) {
  return ref.id;
}

inline object_id target_key(const caors::serialization::external_ref& ref,
                            std::type_identity<object_id>) {
  return object_id{ref.integer_id};
}

template <typename Table>
caors::serialization::external_ref_resolver_ops target_resolver(Table& targets) {
  using namespace caors::serialization;
  using key_type = typename Table::key_type;
  external_ref_resolver_ops ops{};
  ops.identity = objects::make_object_external_ref(key_type{}, {}).identity;
  ops.user_data = &targets;
  ops.resolve = [](const external_ref& ref, void* data) -> void* {
    const auto expected = objects::make_object_external_ref(key_type{}, {});
    if (ref.identity != expected.identity || ref.domain != expected.domain) {
      return nullptr;
    }
    auto& table = *static_cast<Table*>(data);
    auto found = table.find(target_key(ref, std::type_identity<key_type>{}));
    return found == table.end() ? nullptr : static_cast<caors::object*>(&found->second);
  };
  ops.encode = [](const void* instance, type_id type, external_ref& ref, void* data) {
    ref = objects::make_object_external_ref(key_type{}, type);
    if (instance == nullptr) {
      return true;
    }
    for (const auto& [id, target] : *static_cast<const Table*>(data)) {
      if (instance == static_cast<const caors::object*>(&target)) {
        ref = objects::make_object_external_ref(id, type);
        return true;
      }
    }
    return false;
  };
  return ops;
}

} // namespace caors::tests::serialization
