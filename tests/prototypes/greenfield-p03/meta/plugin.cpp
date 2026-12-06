// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "../plugin_export.h"
#include "caors/registration.h"
#include "fixture.h"

#include <cstdio>

namespace {
using namespace p03::meta_test;
struct local_object {
  explicit local_object(int initial) : value(initial) {}
  int value;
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
                          .constructor<int>()
                          .capability(reader::model<local_object>::make())
                          .commit();
  if (status)
    std::fprintf(stderr, "%s: %s\n", name, status.code().message().c_str());
  return !status && registry.find_type<local_object>().capability<reader>();
}
