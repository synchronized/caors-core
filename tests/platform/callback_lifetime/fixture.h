// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/core/erased_storage.h"
#include "caors/core/owned_object.h"

#include <system_error>

struct object_view {
  int value{};
};
using populate_fn = void (*)(caors::erased_storage*, caors::owned_object<object_view>*, int*);

struct lifetime_observation {
  int calls{};
  int destructions{};
  int destructions_at_unload{};
  int unloads{};
};

struct module_callback {
  void* data;
  void (*run)(void*);
  void (*destroy)(void*);
};

using category_fn = const std::error_category* (*)();
using make_callback_fn = void (*)(lifetime_observation*, module_callback*);
