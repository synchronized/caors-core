// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "serialization_test_support.h"

#include <unordered_map>

namespace caors::tests::serialization {

using persistent_target_table = std::unordered_map<guid, object_ptr_target, guid_hash>;

inline caors::serialization::external_ref_resolver_ops
persistent_target_resolver(persistent_target_table& targets) {
  using namespace caors::serialization;
  return {[](const external_ref& ref, void* data) -> void* {
            auto& table = *static_cast<persistent_target_table*>(data);
            if (ref.identity != external_ref_identity::guid ||
                ref.domain != objects::object_ref_domain()) {
              return nullptr;
            }
            auto found = table.find(ref.id);
            return found == table.end() ? nullptr : static_cast<caors::object*>(&found->second);
          },
          &targets, external_ref_identity::guid,
          [](const void* instance, type_id type, external_ref& ref, void* data) {
            ref = objects::make_object_external_ref(guid{}, type);
            if (instance == nullptr) {
              return true;
            }
            const auto& table = *static_cast<const persistent_target_table*>(data);
            for (const auto& [id, target] : table) {
              if (instance == static_cast<const caors::object*>(&target)) {
                ref.id = id;
                return true;
              }
            }
            return false;
          }};
}

} // namespace caors::tests::serialization
