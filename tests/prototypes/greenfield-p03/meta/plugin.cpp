// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "../plugin_export.h"
#include "caors/registration.h"
#include "fixture.h"

#include <cstdio>
#include <vector>

namespace {
using namespace p03::meta_test;
struct actor {
  virtual ~actor() = default;
};
struct local_object : actor {
  explicit local_object(int initial) : value(initial), values{initial, initial + 1} {}
  int value;
  std::vector<int> values;
  int read() const noexcept { return value; }
};

struct lifetime {
  unsigned* count{};
  ~lifetime() {
    if (count)
      ++*count;
  }
} observed;
} // namespace

extern "C" P03_EXPORT bool register_types(caors::meta::registry& registry, const char* name,
                                          p03::shared_key<reader> key, unsigned* closed) {
  observed.count = closed;
  if (key && p03::module_domain().bind(key) != p03::binding::added)
    return false;
  const auto status = caors::registration::type_<local_object>(registry, name)
                          .property("value", &local_object::value)
                          .property("values", &local_object::values)
                          .constructor<int>()
                          .capability(reader::model<local_object>::make())
                          .commit();
  if (status)
    std::fprintf(stderr, "%s: %s\n", name, status.code().message().c_str());
  local_object sample{7};
  actor& base = sample;
  const auto concrete = registry.find_type<local_object>();
  const auto editor = caors::meta::make_any_ref(concrete, sample);
  const auto gameplay = caors::meta::make_any_ref(caors::meta::resolve<actor>(registry), base);
  return !status && editor && gameplay && editor.get_type().find_property("values") &&
         !gameplay.get_type().find_property("values") &&
         !caors::meta::make_any_ref(concrete, base) && concrete.capability<reader>();
}
