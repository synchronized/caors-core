// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "candidate.h"

namespace p03 {
CAORS_LOCAL id draw_from_other_tu(domain&);
}
namespace {
using namespace p03;
struct local_state {};
struct local_cap {};
struct lifetime {
  unsigned* closes{};
  ~lifetime() {
    if (closes)
      ++*closes;
  }
} module;
}
#if defined(_WIN32)
#define P03_EXPORT __declspec(dllexport)
#else
#define P03_EXPORT __attribute__((visibility("default")))
#endif
extern "C" P03_EXPORT void load_candidate(p03::plugin_api* api) {
  *api = {[](domain& d, shared_key<draw_mesh> key) { return d.bind(key); },
          [](domain& d, shared_key<late_type> key) { return d.bind(key); },
          [](domain& d) { return d.query<const draw_mesh&>(); },
          [](domain& d) { return d.query<late_type>(); },
          [](domain& d) { return d.query<local_state>(); },
          [](domain& d) { return d.query<local_cap>(); },
          [](domain& d, shared_key<int> key) { return d.bind(key); },
          [](domain& d) { return d.query<int>(); },
          draw_from_other_tu,
          [](unsigned* closes) { module.closes = closes; }};
}
