// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/core/erased_storage.h"
#include "caors/core/owned_object.h"
#include "caors/core/unique_function.h"
#include "caors/execution/executor_ref.h"
#include "caors/meta/registry_ref.h"
#include "caors/serialization/plan_set.h"

#include <atomic>
#include <latch>
#include <optional>

namespace p04 {
struct observation {
  std::latch entered{1}, resume{1};
  std::atomic<unsigned> storage_destroyed{}, object_destroyed{}, deallocated{}, callbacks{},
      tasks{}, unloaded{};
};
struct actor {
  int health{42};
};
struct products {
  caors::core::erased_storage storage;
  caors::core::owned_object<actor> object;
  caors::memory_resource* resource{};
  caors::meta::registry_ref generation;
  std::optional<caors::serialization::plan_set_ref> plans;
  caors::core::unique_function<void()> event;
  caors::execution::work_item task;
};
using populate_fn = bool (*)(products&, observation&);
} // namespace p04
