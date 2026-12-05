// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "fixture.h"

#include <new>

namespace {

struct module_lifetime {
  lifetime_observation* observed{};
  ~module_lifetime() {
    if (observed != nullptr) {
      observed->destructions_at_unload = observed->destructions;
      ++observed->unloads;
    }
  }
};

module_lifetime lifetime;

struct payload {
  lifetime_observation& observed;
  ~payload() { ++observed.destructions; }
};

} // namespace

#ifdef _WIN32
#define FIXTURE_EXPORT __declspec(dllexport)
#else
#define FIXTURE_EXPORT __attribute__((visibility("default")))
#endif

extern "C" FIXTURE_EXPORT void make_callback(lifetime_observation* observed, module_callback* out) {
  lifetime.observed = observed;
  *out = {new (std::nothrow) payload{*observed},
          [](void* data) { ++static_cast<payload*>(data)->observed.calls; },
          [](void* data) { delete static_cast<payload*>(data); }};
}
