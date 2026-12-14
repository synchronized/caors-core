// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/memory/resource.h"
#include "caors/meta/cap/intrinsic_traits.h"
#include "caors/meta/registration.h"
#include "caors/serialization/cap/codec.h"
#include "caors/serialization/error.h"
#include "caors/serialization/metadata.h"
#include "fixture.h"

#include <atomic>
#include <optional>
#include <thread>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

namespace {

class plugin_object final {
public:
  static constexpr std::string_view object_type_name = "caors.test.plugin.object";
  ~plugin_object();
};

void* create_plugin_object(caors::memory::memory_resource* resource) {
  return caors::memory::make<plugin_object>(resource);
}

void destroy_plugin_object(caors::memory::memory_resource* resource, void* object) noexcept {
  caors::memory::destroy(static_cast<plugin_object*>(object), resource);
}

enum class plugin_enum : int {
  value = 12,
};

struct plugin_nested_type {
  int value = 11;
};

struct plugin_reflected_type {
  int value = 42;
  std::vector<int> values{1, 2, 3};
  std::unordered_set<int> tags{4, 5};
  std::unordered_map<int, int> lookup{{6, 60}};
  std::pair<int, int> pair_value{7, 70};
  std::tuple<int, int> tuple_value{8, 80};
  std::variant<int, float> variant_value{9};
  std::optional<int> optional_value{10};
  plugin_enum enum_value = plugin_enum::value;

  plugin_reflected_type() = default;
  explicit plugin_reflected_type(int initial_value) : value(initial_value) {}
  ~plugin_reflected_type();
  void block() const;
  [[nodiscard]] int proxy_value() const noexcept { return value; }
};

module_observation* observed = nullptr;

plugin_object::~plugin_object() {
  observed->object_destructions.fetch_add(1, std::memory_order_relaxed);
}

plugin_reflected_type::~plugin_reflected_type() {
  observed->destructions.fetch_add(1, std::memory_order_relaxed);
}

void plugin_reflected_type::block() const {
  observed->entered.store(true, std::memory_order_release);
  while (!observed->release.load(std::memory_order_acquire)) {
    std::this_thread::yield();
  }
}

const module_capability test_capability{73};

struct reflected_codec {
  static caors::error write(caors::serialization::writer& out, const plugin_reflected_type& item) {
    return out.write_i64(item.value);
  }
};

} // namespace

extern "C" bool register_fixture_types(caors::meta::registry& draft,
                                       module_observation& observation) {
  using namespace caors::identity;
  if (bind_shared_type(observation.category) != type_binding::added ||
      bind_shared_type(observation.capability) != type_binding::added ||
      bind_shared_type(observation.proxy) != type_binding::added)
    return false;
  observed = &observation;
  if (caors::meta::registration::type_<plugin_object>(draft, plugin_object::object_type_name)
          .factory(&create_plugin_object, &destroy_plugin_object)
          .commit().failed() ||
      caors::meta::registration::enum_<plugin_enum>(draft, "caors.test.plugin.enum")
          .value("value", plugin_enum::value)
          .commit().failed() ||
      caors::meta::registration::type_<plugin_nested_type>(draft, "caors.test.plugin.nested").commit().failed()) {
    return false;
  }
  auto reflected =
      caors::meta::registration::type_<plugin_reflected_type>(draft, "caors.test.plugin.reflected");
  return reflected.metadata(module_category{"fixture"})
              .property("value", &plugin_reflected_type::value, caors::serialization::field{})
              .property("values", &plugin_reflected_type::values)
              .property("tags", &plugin_reflected_type::tags)
              .property("lookup", &plugin_reflected_type::lookup)
              .property("pair", &plugin_reflected_type::pair_value)
              .property("tuple", &plugin_reflected_type::tuple_value)
              .property("variant", &plugin_reflected_type::variant_value)
              .property("optional", &plugin_reflected_type::optional_value)
              .property("enum", &plugin_reflected_type::enum_value)
              .nested<plugin_nested_type>("nested")
              .method("block", &plugin_reflected_type::block)
              .metadata(test_capability)
              .capability(
                  caors::serialization::cap::codec::of<plugin_reflected_type, reflected_codec>())
              .capability(module_proxy_capability::model<plugin_reflected_type>::make())
              .constructor<>()
              .constructor<int>()
              .metadata(caors::serialization::record{})
              .commit().ok();
}
