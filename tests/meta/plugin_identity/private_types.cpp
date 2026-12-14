// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "plugin_identity_test_support.h"
#include "shared_capability_adapter.h"

#include "caors/meta/registry_builder.h"
#include "caors/platform/abi_config.h"

#include <algorithm>

namespace {
// 两个 DLL 编译同一文件。类型拼写相同，每次实际加载都应取得独立编号。
struct local_state {
  int value{};
};
} // namespace

CAORS_TEST_PLUGIN_EXPORT std::uint32_t caors_test_accepts_build(const std::uint32_t* words,
                                                              std::size_t count) noexcept {
  const auto& local = caors::platform::abi_configuration;
  return words && count == local.size() && std::equal(local.begin(), local.end(), words) ? 1u : 0u;
}

CAORS_TEST_PLUGIN_EXPORT bool
caors_test_bind(const caors::tests::plugin_identity::plugin_keys& keys) {
  using namespace caors;
  using late = caors::tests::plugin_identity::late_shared_type;
  const auto private_id = type_id_of<late>();
  if (bind_shared_type(shared_type_key<late>{}) != type_binding::missing ||
      bind_shared_type(keys.late) != type_binding::conflict || type_id_of<late>() != private_id ||
      declare_shared_type<late>())
    return false;
  return bind_shared_type(keys.value) == type_binding::added &&
         bind_shared_type(keys.contract) == type_binding::added &&
         bind_shared_type(keys.contract) == type_binding::duplicate;
}

CAORS_TEST_PLUGIN_EXPORT void caors_test_read_scalars(caors::tests::plugin_identity::scalar_ids& ids,
                                                       caors::type_id& character,
                                                       caors::type_id& byte) noexcept {
  ids = caors::tests::plugin_identity::builtin_ids();
  character = caors::type_id_of<char>();
  byte = caors::type_id_of<std::byte>();
}

CAORS_TEST_PLUGIN_EXPORT std::uint64_t caors_test_private_id() noexcept {
  return caors::type_id_of<const local_state&>().value();
}

CAORS_TEST_PLUGIN_EXPORT bool caors_test_register_private(caors::meta::registry_builder& registry,
                                                          const char* name) {
  return !caors::declare_shared_type<local_state>() &&
         registry.type<local_state>({}, name).commit().ok();
}
