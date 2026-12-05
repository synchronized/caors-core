// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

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

using make_callback_fn = void (*)(lifetime_observation*, module_callback*);
