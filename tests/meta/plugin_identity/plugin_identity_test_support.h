// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/error.h"
#include "caors/identity/stable_type_id.h"
#include "caors/identity/type_id.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace caors::meta {
class registry_builder;
}

namespace caors::tests::plugin_identity {

struct shared_plugin_type final {
  int value = 0;
};

// 只在插件 A 的注册代提供，不能经原生描述泄漏到 B 或宿主。
inline constexpr auto plugin_a_stable_id =
    caors::stable_type_id::literal("f134a890-22c5-4e26-a68f-16b44e562a5e");

struct marker_contract;
struct late_shared_type {};
struct plugin_keys {
  caors::shared_type_key<shared_plugin_type> value;
  caors::shared_type_key<marker_contract> contract;
  caors::shared_type_key<late_shared_type> late;
};

using scalar_ids = std::array<std::uint64_t, 13>;
CAORS_LOCAL inline scalar_ids builtin_ids() noexcept {
  using caors::type_id_of;
  return {type_id_of<bool>().value(), type_id_of<int>().value(), type_id_of<unsigned>().value(),
          type_id_of<float>().value(), type_id_of<double>().value(), type_id_of<std::int8_t>().value(),
          type_id_of<std::uint8_t>().value(), type_id_of<std::int16_t>().value(),
          type_id_of<std::uint16_t>().value(), type_id_of<std::int32_t>().value(),
          type_id_of<std::uint32_t>().value(), type_id_of<std::int64_t>().value(),
          type_id_of<std::uint64_t>().value()};
}
using read_scalars_fn = void (*)(scalar_ids&, caors::type_id&, caors::type_id&) noexcept;
using bind_fn = bool (*)(const plugin_keys&);
using private_register_fn = bool (*)(meta::registry_builder&, const char*);
using type_id_fn = std::uint64_t (*)() noexcept;
using register_type_fn = void (*)(meta::registry_builder*, caors::error*) noexcept;

} // namespace caors::tests::plugin_identity

#if defined(_WIN32)
#define CAORS_TEST_PLUGIN_EXPORT extern "C" __declspec(dllexport)
#else
#define CAORS_TEST_PLUGIN_EXPORT extern "C" __attribute__((visibility("default")))
#endif
