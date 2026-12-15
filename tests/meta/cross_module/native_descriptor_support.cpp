// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "cross_module_test_support.h"

#include "caors/meta/detail/type/access.h"

#include <vector>

namespace caors::tests::cross_module {

const void* native_descriptor_from_support_tu() noexcept {
  return meta::detail::type_access::native_of(meta::resolve<cross_module_static_type>());
}

const void* sequence_binding_from_support_tu() noexcept {
  return meta::cap::detail::selected_binding<meta::cap::sequence>(
      meta::resolve<std::vector<int>>());
}

const void* scalar_binding_from_support_tu() noexcept {
  return meta::cap::detail::selected_binding<meta::cap::scalar>(meta::resolve<std::string>());
}

error register_schema_actor(meta::registry_builder& types) {
  return types
      .type<cross_module_schema_actor>(
          caors::stable_type_id::literal("d50cccab-8fc4-4302-b290-e00aa49023ff"))
      .metadata(serialization::record{.version = 1})
      .property<&cross_module_schema_actor::id>("id")(serialization::field{.name = "actor_id"})
      .property<&cross_module_schema_actor::health>("health")(serialization::field{})
      .commit();
}

} // namespace caors::tests::cross_module
