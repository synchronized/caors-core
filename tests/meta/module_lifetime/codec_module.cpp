// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/registration.h"
#include "caors/serialization/cap/codec.h"
#include "caors/serialization/metadata.h"
#include "fixture.h"

namespace {

struct second_plugin_type {
  int value = 24;
};

struct logical_codec {
  static caors::error write(caors::serialization::writer& out, const second_plugin_type&) {
    return out.write_string("second-plugin-result-requires-owned-storage");
  }
};

} // namespace

extern "C" bool register_fixture_types(caors::meta::registry& draft, module_observation&) {
  caors::meta::context context{draft};
  return !caors::registration::type_<second_plugin_type>(context, "caors.test.plugin.second")
              .property("value", &second_plugin_type::value, caors::serialization::field{})
              .capability(caors::serialization::cap::codec::of<second_plugin_type, logical_codec>())
              .metadata(caors::serialization::record{})
              .commit();
}
