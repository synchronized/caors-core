// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "../greenfield-p03/plugin_export.h"
#include "caors/meta/registry_builder.h"
#include "fixture.h"

namespace {
using namespace p04;
struct lifetime {
  observation* seen{};
  ~lifetime() {
    if (seen)
      ++seen->unloaded;
  }
} image;
struct erased_payload {
  erased_payload() = default;
  erased_payload(const erased_payload&) = delete;
  ~erased_payload() { ++image.seen->storage_destroyed; }
};
struct plugin_actor : actor {
  ~plugin_actor() { ++image.seen->object_destroyed; }
};
class plugin_resource final : public caors::memory_resource {
  void* do_allocate(std::size_t n, std::size_t a) override {
    return caors::base::default_resource().allocate(n, a);
  }
  void do_deallocate(void* p, std::size_t n, std::size_t a) override {
    caors::base::default_resource().deallocate(p, n, a);
    ++image.seen->deallocated;
  }
  bool do_is_equal(const memory_resource& other) const noexcept override { return this == &other; }
} resource;
} // namespace

extern "C" P03_EXPORT bool populate(p04::products& out, p04::observation& seen) {
  image.seen = &seen;
  out.storage.emplace<erased_payload>();
  out.object = caors::core::make_owned_as<p04::actor, plugin_actor>();
  out.resource = &resource;
  out.event = caors::core::unique_function<void()>{[&seen] { ++seen.callbacks; }};
  out.task = caors::execution::work_item{[&seen]() noexcept {
    seen.entered.count_down();
    seen.resume.wait();
    ++seen.tasks;
  }};
  caors::meta::registry_builder builder;
  if (builder.type<actor>({}, "p04.actor").property<&actor::health>("health").commit() ||
      builder.type<int>(caors::core::declared_type_guid<int>(), "i32").commit())
    return false;
  auto registry = builder.build();
  if (!registry)
    return false;
  out.generation = *registry;
  caors::serialization::plan_set_builder plans{*registry};
  if (plans.add_root<int>())
    return false;
  auto built = plans.build();
  if (!built)
    return false;
  out.plans.emplace(std::move(*built));
  return true;
}
