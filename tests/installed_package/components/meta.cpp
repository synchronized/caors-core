// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/data/identified_sequence.h"
#include "caors/meta/method.h"
#include "caors/meta/registry_builder.h"
#include "caors/meta/value/value_path.h"

#ifdef GLM_FORCE_DEPTH_ZERO_TO_ONE
#error "反射组件向调用方传播了 GLM 设置"
#endif

namespace {
struct inventory {
  caors::identified_sequence<int> counts;
  int read() const { return 1; }
  int add(int n) const { return n + 1; }
};
} // namespace

int main() {
  using namespace caors;
  constexpr auto inventory_id = guid::literal("5c1b8486-0cb5-44b9-b43e-bb180de32a95");
  constexpr auto item_id = guid::literal("0a84d091-bfeb-46c4-841a-72b2cd489299");
  meta::registry_builder builder;
  if (builder.type<inventory>(caors::stable_type_id{inventory_id})
          .property<&inventory::counts>("counts")
          .method<&inventory::read>("read")
          .method<&inventory::add>("read")
          .commit()
          .failed())
    return 1;
  const auto registry = builder.build();
  if (!registry)
    return 1;
  const auto type = registry->resolve<inventory>();
  const meta::method first = type.find_method("read");
  const meta::overloads group = type.find_overloads("read");
  if (!first || first.parameter_count() != 0 || group.size() != 2 || group.single())
    return 3;
  std::size_t candidate_count = 0;
  for (auto candidate : type.find_overloads("read")) {
    if (!candidate || candidate.parameter_count() != candidate_count)
      return 3;
    ++candidate_count;
  }
  if (candidate_count != group.methods().size() || !group.at(1) || group.at(candidate_count))
    return 3;
  inventory instance;
  const auto invoked = type.invoke("read", meta::make_any_ref(type, instance), 10);
  if (!invoked.try_cast<const int>() || *invoked.try_cast<const int>() != 11)
    return 3;
  meta::registry_builder next;
  const caors::stable_type_id stable{inventory_id};
  if (next.type<inventory>(stable).property<&inventory::counts>("counts").commit().failed())
    return 2;
  const auto foreign = next.build();
  if (!foreign || !foreign->resolve(stable) || type.same_context_type(foreign->resolve(stable)))
    return 2;
  auto owned = meta::make_any(type);
  auto descriptor = meta::make_any<meta::type>(type);
  auto* items = owned.try_cast<inventory>();
  if (!owned.get_type().same_context_type(type) || !descriptor.try_cast<meta::type>() || !items ||
      !items->counts.emplace(0, item_id, 3))
    return 1;
  const auto root = owned.borrow();
  const meta::value_path path{meta::property_step{"counts"}, meta::identity_step{item_id}};
  const auto slot = meta::resolve_path<meta::cap::access::read_write>(*registry, root, path);
  if (!slot || meta::resolve_path<meta::cap::access::read_write>(*foreign, root, path))
    return 1;
  const auto set_count = [&](double count) {
    return meta::scalar_convert(*slot, meta::make_any_ref(registry->resolve<double>(), count));
  };
  if (!set_count(2.0) || set_count(2.5))
    return 1;
  const auto value = meta::read_path(*registry, root, path);
  const auto* count = value ? value->try_cast<const int>() : nullptr;
  return count && *count == 2 ? 0 : 1;
}
