// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/metadata.h"
#include "support/benchmark_support.h"

#include "caors/meta/registration.h"

#include <ctrack.hpp>

#include <cstdlib>

namespace {

struct registry_lookup_primary_type {
  int value = 0;
  [[nodiscard]] int get_value() const noexcept { return value; }
};

struct registry_lookup_frozen_type {
  int value = 0;
  [[nodiscard]] int get_value() const noexcept { return value; }
};

struct registry_lookup_derived : registry_lookup_frozen_type {};

} // namespace

namespace caors::benchmarks {

void benchmark_meta_lookup(const caors::meta::registry& registry, std::size_t iterations) {
  {
    CTRACK_NAME("meta.resolve");
    for (std::size_t index = 0; index < iterations; ++index) {
      const caors::meta::type type = caors::meta::resolve<benchmark_actor>();
      consume(type.valid() ? 1U : 0U);
    }
  }

  {
    CTRACK_NAME("meta.find_registered");
    for (std::size_t index = 0; index < iterations; ++index) {
      const caors::meta::type type = registry.find_type<benchmark_actor>();
      consume(type.valid() ? 1U : 0U);
    }
  }

  caors::meta::registry_builder primary_registry_builder{};
  if (primary_registry_builder
          .type<registry_lookup_primary_type>("caors.benchmark.registry.primary")
          .property<&registry_lookup_primary_type::value>("value")(caors::serialization::field{})
          .method<&registry_lookup_primary_type::get_value>("get_value")
          .metadata(caors::serialization::record{})
          .commit()
          .failed()) {
    std::abort();
  }
  const auto primary_registry_owner = primary_registry_builder.build().value();
  const auto& primary_registry = *primary_registry_owner;
  const caors::meta::type primary_type = primary_registry.find_type<registry_lookup_primary_type>();
  const caors::type_id primary_id = primary_type.id();

  caors::meta::registry_builder frozen_registry_builder;
  if (frozen_registry_builder.type<registry_lookup_frozen_type>("caors.benchmark.registry.frozen")
          .property<&registry_lookup_frozen_type::value>("value")(caors::serialization::field{})
          .method<&registry_lookup_frozen_type::get_value>("get_value")
          .metadata(caors::serialization::record{})
          .commit()
          .failed()) {
    std::abort();
  }
  if (frozen_registry_builder.type<registry_lookup_derived>("caors.benchmark.registry.derived")
          .base<registry_lookup_frozen_type>()
          .commit()
          .failed())
    std::abort();
  const auto frozen_registry_owner = frozen_registry_builder.build().value();
  const auto& frozen_registry = *frozen_registry_owner;
  const caors::meta::type frozen_type = frozen_registry.find_type<registry_lookup_frozen_type>();
  const caors::type_id frozen_id = frozen_type.id();
  const caors::string_name frozen_property_name{"value"};
  const caors::string_name frozen_method_name{"get_value"};

  {
    CTRACK_NAME("meta.registry.primary_find_type_id");
    for (std::size_t index = 0; index < iterations; ++index) {
      const caors::meta::type type = primary_registry.find_type(primary_id);
      consume(type.valid() ? 1U : 0U);
    }
  }

  {
    CTRACK_NAME("meta.registry.frozen_find_type_id");
    for (std::size_t index = 0; index < iterations; ++index) {
      const caors::meta::type type = frozen_registry.find_type(frozen_id);
      consume(type.valid() ? 1U : 0U);
    }
  }

  {
    CTRACK_NAME("meta.registry.frozen_contains");
    for (std::size_t index = 0; index < iterations; ++index) {
      consume(frozen_registry.contains(frozen_id) ? 1U : 0U);
    }
  }

  {
    CTRACK_NAME("meta.registry.frozen_property_lookup");
    for (std::size_t index = 0; index < iterations; ++index) {
      const caors::meta::property property = frozen_type.find_property(frozen_property_name);
      consume(property ? 1U : 0U);
    }
  }

  {
    CTRACK_NAME("meta.registry.frozen_method_lookup");
    for (std::size_t index = 0; index < iterations; ++index) {
      const caors::meta::overload_set method = frozen_type.find_overloads(frozen_method_name);
      consume(method ? 1U : 0U);
    }
  }

  // 名称驻留和结果核验放在计时区间外，避免未命中误测成字符串查找。
  const auto derived = frozen_registry.find_type<registry_lookup_derived>();
  constexpr auto inherited = caors::meta::member_search::include_bases;
  const caors::string_name missing{"absent"};
  if (!derived.find_property(frozen_property_name, inherited) ||
      !derived.find_overloads(frozen_method_name, inherited) ||
      derived.find_property(missing, inherited) || derived.find_overloads(missing, inherited) ||
      frozen_type.find_property(missing) || frozen_type.find_overloads(missing))
    std::abort();

  {
    CTRACK_NAME("meta.registry.property_local_miss");
    for (std::size_t index = 0; index < iterations; ++index)
      consume(frozen_type.find_property(missing) ? 1U : 0U);
  }

  {
    CTRACK_NAME("meta.registry.property_inherited_hit");
    for (std::size_t index = 0; index < iterations; ++index)
      consume(derived.find_property(frozen_property_name, inherited) ? 1U : 0U);
  }

  {
    CTRACK_NAME("meta.registry.property_inherited_miss");
    for (std::size_t index = 0; index < iterations; ++index)
      consume(derived.find_property(missing, inherited) ? 1U : 0U);
  }

  {
    CTRACK_NAME("meta.registry.method_local_miss");
    for (std::size_t index = 0; index < iterations; ++index)
      consume(frozen_type.find_overloads(missing) ? 1U : 0U);
  }

  {
    CTRACK_NAME("meta.registry.method_inherited_hit");
    for (std::size_t index = 0; index < iterations; ++index)
      consume(derived.find_overloads(frozen_method_name, inherited) ? 1U : 0U);
  }

  {
    CTRACK_NAME("meta.registry.method_inherited_miss");
    for (std::size_t index = 0; index < iterations; ++index)
      consume(derived.find_overloads(missing, inherited) ? 1U : 0U);
  }

  {
    CTRACK_NAME("meta.registry.primary_record_metadata_lookup");
    for (std::size_t index = 0; index < iterations; ++index) {
      const auto* record = primary_type.metadata().find<caors::serialization::record>();
      consume(record ? 1U : 0U);
    }
  }

  {
    CTRACK_NAME("meta.registry.frozen_record_metadata_lookup");
    for (std::size_t index = 0; index < iterations; ++index) {
      const auto* record = frozen_type.metadata().find<caors::serialization::record>();
      consume(record ? 1U : 0U);
    }
  }
}

} // namespace caors::benchmarks
