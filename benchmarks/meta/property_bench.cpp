// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "support/benchmark_support.h"

#include "caors/meta/property_accessor.h"

#include <ctrack.hpp>

#include <cstdlib>
#include <iostream>
#include <optional>

namespace caors::benchmarks {

void benchmark_properties(const caors::meta::registry& registry, std::size_t iterations) {
  benchmark_actor actor{7, 95.5F, true, "Ada"};
  const caors::meta::type type = registry.find_type<benchmark_actor>();
  const auto instance = caors::meta::make_any_ref(type, actor);
  const caors::meta::property id_property = type.find_property("id");
  const caors::meta::property health_property = type.find_property("health_int");
  const caors::meta::property referenced_property = type.find_property("referenced_value");
  const caors::meta::property readonly_property = type.find_property("readonly_id");
  const auto id_accessor = meta::compile_property_accessor(id_property);
  const auto frozen_type = frozen_actor_plan().type;
  const auto frozen_host = meta::make_any_ref(frozen_type, actor);
  const auto field = frozen_type.find_property("id");
  const auto accessor = meta::compile_property_accessor(field);
  const auto position = field.bind(frozen_host);
  if (!id_property || !health_property || !referenced_property || !readonly_property ||
      !id_accessor || !accessor || accessor.get_ref(&actor).data() != &actor.id ||
      position.try_borrow().data() != &actor.id) {
    std::cerr << "benchmark 属性未注册\n";
    std::exit(EXIT_FAILURE);
  }

  {
    CTRACK_NAME("meta.property.member_get_set_direct");
    for (std::size_t index = 0; index < iterations; ++index) {
      actor.id = static_cast<int>(index);
      consume(static_cast<std::uintptr_t>(actor.id));
    }
  }

  {
    CTRACK_NAME("meta.property.member_get_set_typed");
    for (std::size_t index = 0; index < iterations; ++index) {
      const int value = static_cast<int>(index);
      if (!id_property.try_set(instance, value)) {
        std::cerr << "写入 member 属性失败\n";
        std::exit(EXIT_FAILURE);
      }
      const std::optional<int> current = id_property.try_get<int>(instance);
      consume(static_cast<std::uintptr_t>(current.value_or(0)));
    }
  }

  // 相同字段、宿主和读写负载，分别测量每次定位及复用同一宿主位置的开销。
  const auto measure_borrow = [&](auto borrow) {
    for (std::size_t index = 0; index < iterations; ++index) {
      const auto ref = borrow();
      if (!ref.try_set(static_cast<int>(index))) {
        std::cerr << "写入借用属性失败\n";
        std::exit(EXIT_FAILURE);
      }
      const int* current = ref.template try_get<int>();
      consume(static_cast<std::uintptr_t>(current == nullptr ? 0 : *current));
    }
  };
  {
    CTRACK_NAME("meta.property.member_get_set_compiled");
    measure_borrow([&] { return id_accessor.get_ref(&actor); });
  }
  {
    CTRACK_NAME("meta.property.frozen_compiled");
    measure_borrow([&] { return accessor.get_ref(&actor); });
  }
  {
    CTRACK_NAME("meta.property.frozen_get_ref");
    measure_borrow([&] { return field.get_ref(frozen_host); });
  }
  {
    CTRACK_NAME("meta.property.frozen_bind");
    measure_borrow([&] { return field.bind(frozen_host).try_borrow(); });
  }
  {
    CTRACK_NAME("meta.property.frozen_bound");
    measure_borrow([&] { return position.try_borrow(); });
  }

  {
    CTRACK_NAME("meta.property.readonly_get_any");
    for (std::size_t index = 0; index < iterations; ++index) {
      const auto current = readonly_property.get_any(instance);
      consume(static_cast<std::uintptr_t>(*current.try_cast<const int>()));
    }
  }

  {
    const auto location = referenced_property.bind(instance);
    const auto native = referenced_property.get_type();
    CTRACK_NAME("meta.property.reference_setter_borrow");
    for (std::size_t index = 0; index < iterations; ++index) {
      const int value = static_cast<int>(index % 100);
      if (!location.set(meta::make_any_ref(native, value))) {
        std::cerr << "写入 reference getter/setter typed 属性失败\n";
        std::exit(EXIT_FAILURE);
      }
      consume(static_cast<std::uintptr_t>(*location.try_borrow_const().try_get<int>()));
    }
  }

  {
    CTRACK_NAME("meta.property.member_get_set_any");
    for (std::size_t index = 0; index < iterations; ++index) {
      const int value = static_cast<int>(index);
      if (!id_property.try_set_any(instance, caors::meta::make_any<int>(value))) {
        std::cerr << "写入 member 属性 value 失败\n";
        std::exit(EXIT_FAILURE);
      }
      const caors::meta::any current = id_property.get_any(instance);
      consume(static_cast<std::uintptr_t>(*current.try_cast<const int>()));
    }
  }

  {
    CTRACK_NAME("meta.property.lookup_get_set_any");
    for (std::size_t index = 0; index < iterations; ++index) {
      const int value = static_cast<int>(index);
      if (!instance.get_type().find_property("id").try_set_any(instance,
                                                               caors::meta::make_any<int>(value))) {
        std::cerr << "写入 instance 属性 value 失败\n";
        std::exit(EXIT_FAILURE);
      }
      const caors::meta::any current = instance.get_type().find_property("id").get_any(instance);
      consume(static_cast<std::uintptr_t>(*current.try_cast<const int>()));
    }
  }

  {
    CTRACK_NAME("meta.property.accessor_get_set_any");
    for (std::size_t index = 0; index < iterations; ++index) {
      const int value = static_cast<int>(index % 100);
      const caors::any boxed = caors::meta::make_any<int>(value);
      if (!health_property.try_set_any(instance, boxed)) {
        std::cerr << "写入 getter/setter 属性失败\n";
        std::exit(EXIT_FAILURE);
      }
      caors::any current = health_property.get_any(instance);
      const int* current_value = current.try_cast<const int>();
      consume(static_cast<std::uintptr_t>(current_value == nullptr ? 0 : *current_value));
    }
  }
}

} // namespace caors::benchmarks
