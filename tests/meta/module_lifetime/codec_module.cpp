// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/registration.h"
#include "caors/serialization/cap/codec.h"
#include "caors/serialization/codec.h"
#include "caors/serialization/error.h"
#include "caors/serialization/types.h"
#include "fixture.h"

#include <string_view>

namespace {

struct second_plugin_type {
  int value = 24;
};

struct logical_codec {
  static caors::error write(caors::serialization::logical::writer& out,
                            const second_plugin_type& item) {
    return out.write_i64(item.value);
  }
};

caors::serialization::variant_result make_value(const caors::serialization::context& context,
                                                const caors::meta::any_ref& source) {
  const auto* value = source.try_get<second_plugin_type>();
  if (value == nullptr) {
    return caors::fail<caors::variant>({caors::serialization::errc::invalid_type});
  }
  return caors::ok(
      caors::variant::from(std::string_view{"second-plugin-result-requires-owned-storage"},
                           context.effective_result_resource()));
}

const caors::serialization::codec_ops legacy_ops{nullptr, nullptr, nullptr, nullptr, &make_value};

} // namespace

extern "C" bool register_fixture_types(caors::meta::registry& draft, module_observation&) {
  caors::meta::context context{draft};
  return !caors::registration::type_<second_plugin_type>(context, "caors.test.plugin.second")
              .meta()
              .property("value", &second_plugin_type::value)
              .capability(caors::serialization::cap::codec::of<second_plugin_type, logical_codec>())
              .capability(legacy_ops)
              .serialization()
              .field("value")
              .commit();
}
