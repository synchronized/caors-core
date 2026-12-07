// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "plugin_identity_test_support.h"
#include "shared_capability_adapter.h"

#include "caors/identity/runtime/string_name.h"
#include "caors/identity/runtime/type_id.h"
#include "caors/meta/registry_builder.h"

namespace {
// 在模块初始化期间取得契约编号，宿主随后检查此快照并调用实际绑定。
const auto initial_contract_id =
    caors::meta::cap::contract_id<caors::tests::plugin_identity::marker_contract>();
} // namespace

CAORS_TEST_PLUGIN_EXPORT std::uint64_t caors_test_plugin_a_type_id() noexcept {
  return caors::type_id_of<
             caors::tests::plugin_identity::shared_plugin_type>()
      .value();
}

CAORS_TEST_PLUGIN_EXPORT void
caors_test_plugin_a_register_type(caors::meta::registry_builder* builder,
                                  caors::error* status) noexcept {
  using namespace caors::tests::plugin_identity;
  *status = builder->type<shared_plugin_type>({}).commit();
  if (*status)
    return;
  *status = builder->extend<shared_plugin_type>()
                .capability<marker_contract>({{[] { return 7; }}})
                .commit();
}

CAORS_TEST_PLUGIN_EXPORT std::uint64_t caors_test_plugin_a_contract_id() noexcept {
  return initial_contract_id.value();
}

CAORS_TEST_PLUGIN_EXPORT void caors_test_plugin_a_name(caors::string_name* result) {
  *result = caors::string_name{"caors.identity.shared.name"};
}

CAORS_TEST_PLUGIN_EXPORT void* caors_test_plugin_a_create() {
  return new caors::tests::plugin_identity::shared_plugin_type{42};
}
CAORS_TEST_PLUGIN_EXPORT int caors_test_plugin_a_destroy(void* object) noexcept {
  auto* value = static_cast<caors::tests::plugin_identity::shared_plugin_type*>(object);
  const int result = value->value;
  delete value;
  return result;
}
