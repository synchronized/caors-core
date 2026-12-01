// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/adapters/stl.h"
#include "caors/object.h"
#include "caors/registration.h"
#include "caors/serialization/codec.h"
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

class plugin_object final : public caors::object_base<plugin_object> {
public:
  static constexpr std::string_view object_type_name = "caors.test.plugin.object";
  ~plugin_object() override;
};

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
  caors::object_ptr<caors::object> object_pointer{};
  caors::object_handle object_handle{};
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

caors::serialization::variant_result make_codec_value(const caors::serialization::context&,
                                                      const caors::meta::any& source) {
  const auto* value = source.try_get<plugin_reflected_type>();
  return value != nullptr ? caors::ok(caors::variant::from(static_cast<std::int64_t>(value->value)))
                          : caors::fail<caors::variant>(
                                {caors::error_domain::serialization, caors::errc::invalid_type});
}

caors::serialization::variant_result make_codec_value_ref(const caors::serialization::context&,
                                                          const caors::meta::any_ref& source) {
  const auto* value = source.try_get<plugin_reflected_type>();
  return value != nullptr ? caors::ok(caors::variant::from(static_cast<std::int64_t>(value->value)))
                          : caors::fail<caors::variant>(
                                {caors::error_domain::serialization, caors::errc::invalid_type});
}

const caors::serialization::codec_ops test_codec{
    nullptr, nullptr, nullptr, &make_codec_value, &make_codec_value_ref,
};

} // namespace

extern "C" bool register_fixture_types(caors::meta::registry& draft,
                                       module_observation& observation) {
  observed = &observation;
  caors::meta::context context{draft};
  if (caors::registration::type_<caors::object>(context, caors::object::static_type_name())
          .commit() ||
      caors::registration::type_<plugin_object>(context, plugin_object::object_type_name)
          .parent<caors::object>()
          .meta()
          .factory()
          .commit() ||
      caors::registration::enum_<plugin_enum>(context, "caors.test.plugin.enum")
          .value("value", plugin_enum::value)
          .commit() ||
      caors::registration::type_<plugin_nested_type>(context, "caors.test.plugin.nested")
          .commit()) {
    return false;
  }
  auto reflected =
      caors::registration::type_<plugin_reflected_type>(context, "caors.test.plugin.reflected");
  return !reflected.meta()
              .property("value", &plugin_reflected_type::value)
              .property("values", &plugin_reflected_type::values)
              .property("tags", &plugin_reflected_type::tags)
              .property("lookup", &plugin_reflected_type::lookup)
              .property("pair", &plugin_reflected_type::pair_value)
              .property("tuple", &plugin_reflected_type::tuple_value)
              .property("variant", &plugin_reflected_type::variant_value)
              .property("optional", &plugin_reflected_type::optional_value)
              .property("object_pointer", &plugin_reflected_type::object_pointer)
              .property("object_handle", &plugin_reflected_type::object_handle)
              .property("enum", &plugin_reflected_type::enum_value)
              .nested<plugin_nested_type>("nested")
              .method("block", &plugin_reflected_type::block)
              .capability(&test_capability)
              .capability(test_codec)
              .capability<module_proxy_capability>()
              .factory()
              .constructor<int>()
              .serialization()
              .field("value")
              .commit();
}
