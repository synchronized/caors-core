// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "scalar_probe.h"

namespace p03 {
struct draw_mesh {};
struct late_type {};
struct plugin_api {
  binding (*bind_draw)(domain&, shared_key<draw_mesh>);
  binding (*bind_late)(domain&, shared_key<late_type>);
  id (*draw)(domain&);
  id (*late)(domain&);
  id (*local)(domain&);
  id (*local_capability)(domain&);
  binding (*bind_integer)(domain&, shared_key<int>);
  samples::result (*scalars)(domain&);
  samples::metadata (*declarations)();
  id (*draw_other_tu)(domain&);
  void (*on_unload)(unsigned*);
};
using open_plugin = void (*)(plugin_api*);
}
