// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta.h"
#include "caors/registration.h"

#include <catch2/catch_all.hpp>

#include <array>

namespace {

struct meta_api_actor {
  int health = 7;

  int add_health(int delta) {
    health += delta;
    return health;
  }
};

class meta_api_instance_owner {
public:
  static constexpr std::string_view registered_name = "caors.test.meta.api.instance_owner";

  int health = 7;

  int add_health(int delta) {
    health += delta;
    return health;
  }

  int read_health() const { return health; }
};

struct meta_api_const_owner {
  int health = 7;

  int add_health(int delta) {
    health += delta;
    return health;
  }

  int read_health() const { return health; }
};

struct meta_api_cached_owner {
  int health = 7;

  int add_health(int delta) {
    health += delta;
    return health;
  }
};

enum class meta_api_state {
  idle,
  running,
};

} // namespace

TEST_CASE("meta api - class builder registers properties and methods", "[meta][api]") {
  const caors::error status =
      caors::registration::type_<meta_api_actor>("caors.test.meta.api.actor")
          .meta()
          .property("health", &meta_api_actor::health)
          .method("add_health", &meta_api_actor::add_health)
          .commit();
  CHECK_FALSE(status);

  caors::meta::type type = caors::meta::find<meta_api_actor>();
  REQUIRE(type.valid());
  CHECK(type.name() == "caors.test.meta.api.actor");
  CHECK(type.id() == caors::meta::id_of<meta_api_actor>());
  CHECK(type.size() == sizeof(meta_api_actor));
  CHECK(type.alignment() == alignof(meta_api_actor));
  CHECK(type.value_constructible());
  CHECK(type.property_count() == 1);
  CHECK(type.method_count() == 1);

  caors::meta::property property = type.find_property("health");
  REQUIRE(property.valid());

  meta_api_actor actor{};
  const caors::meta::value health = property.get_value(caors::meta::make_any_ref(actor));
  REQUIRE(health.is_i64());
  CHECK(health.as_i64() == 7);
  CHECK(property.try_set_value(caors::meta::make_any_ref(actor), caors::meta::value{11}));
  CHECK(actor.health == 11);

  caors::meta::method method = type.find_method("add_health").single();
  REQUIRE(method.valid());

  std::array<caors::meta::value, 1> arguments{caors::meta::value{5}};
  const caors::meta::invoke_value_result result =
      method.invoke(caors::meta::make_any_ref(actor), arguments);
  REQUIRE(result.has_value());
  REQUIRE(result.value().is_i64());
  CHECK(result.value().as_i64() == 16);
  CHECK(actor.health == 16);
}

TEST_CASE("meta api - cached property and method handles support hot loops", "[meta][api]") {
  const caors::error status =
      caors::registration::type_<meta_api_cached_owner>("caors.test.meta.api.cached_owner")
          .meta()
          .property("health", &meta_api_cached_owner::health)
          .method("add_health", &meta_api_cached_owner::add_health)
          .commit();
  CHECK_FALSE(status);

  const caors::meta::type type = caors::meta::find<meta_api_cached_owner>();
  REQUIRE(type);

  const caors::meta::property health = type.find_property("health");
  const caors::meta::method_set add_health = type.find_method("add_health");
  REQUIRE(health);
  REQUIRE(add_health);

  meta_api_cached_owner owner{};
  const auto instance = caors::meta::make_any_ref(owner);

  for (int index = 0; index < 3; ++index) {
    REQUIRE(health.try_set_value(instance, caors::meta::value{index}));
    const caors::meta::value current = health.get_value(instance);
    REQUIRE(current.is_i64());
    CHECK(current.as_i64() == index);

    std::array<caors::meta::value, 1> arguments{caors::meta::value{1}};
    const caors::meta::invoke_value_result result = add_health.invoke(instance, arguments);
    REQUIRE(result.has_value());
    REQUIRE(result.value().is_i64());
    CHECK(result.value().as_i64() == index + 1);
  }
}

TEST_CASE("meta api - enum builder registers enum type", "[meta][api]") {
  const caors::error status =
      caors::registration::enum_<meta_api_state>("caors.test.meta.api.state").commit();
  CHECK_FALSE(status);

  caors::meta::type type = caors::meta::find<meta_api_state>();
  REQUIRE(type.valid());
  CHECK(type.name() == "caors.test.meta.api.state");
  CHECK(type.kind() == caors::meta::type_kind::enumeration);
}

TEST_CASE("meta api - instance reads writes and calls reflected members", "[meta][api]") {
  const caors::error status = caors::registration::type_<meta_api_instance_owner>(meta_api_instance_owner::registered_name)
                                  .meta()
                                  .property("health", &meta_api_instance_owner::health)
                                  .method("add_health", &meta_api_instance_owner::add_health)
                                  .method("read_health", &meta_api_instance_owner::read_health)
                                  .commit();
  CHECK_FALSE(status);

  meta_api_instance_owner owner{};
  auto instance = caors::meta::make_any_ref(owner);
  REQUIRE(instance);
  CHECK(instance.get_type().name() == meta_api_instance_owner::registered_name);
  CHECK(instance.get_type().property_count() == 1);
  CHECK(instance.get_type().method_count() == 2);
  CHECK(instance.get_type().property_at(0).name() == "health");
  CHECK(instance.get_type().method_at(1).valid());

  const caors::meta::value health = instance.get_type().find_property("health").get_value(instance);
  REQUIRE(health.is_i64());
  CHECK(health.as_i64() == 7);

  CHECK(instance.get_type().find_property("health").try_set_value(instance, 11));
  CHECK(owner.health == 11);

  caors::meta::invoke_value_result result =
      instance.get_type()
          .find_method("add_health")
          .invoke(instance, std::array{caors::meta::value{5}});
  REQUIRE(result.has_value());
  REQUIRE(result.value().is_i64());
  CHECK(result.value().as_i64() == 16);
  CHECK(owner.health == 16);
}

TEST_CASE("meta api - instance handles invalid and missing members", "[meta][api]") {
  caors::meta::any_ref invalid{};
  CHECK_FALSE(invalid);
  CHECK_FALSE(invalid.get_type());
  CHECK(invalid.get_type().property_count() == 0);
  CHECK(invalid.get_type().method_count() == 0);
  CHECK_FALSE(invalid.get_type().find_property("missing"));
  CHECK_FALSE(invalid.get_type().find_method("missing"));
  CHECK(invalid.get_type().find_property("missing").get_value(invalid).is_null());
  CHECK_FALSE(invalid.get_type().find_property("missing").get_ref(invalid));
  CHECK_FALSE(invalid.get_type().find_property("missing").try_set_value(invalid, 1));
  CHECK_FALSE(invalid.get_type().find_method("missing").invoke(invalid));

  meta_api_instance_owner owner{};
  auto instance = caors::meta::make_any_ref(owner);
  CHECK_FALSE(instance.get_type().find_property("missing"));
  CHECK_FALSE(instance.get_type().find_method("missing"));
  CHECK(instance.get_type().find_property("missing").get_value(instance).is_null());
  CHECK_FALSE(instance.get_type().find_property("missing").get_ref(instance));
  CHECK_FALSE(instance.get_type().find_property("missing").try_set_value(instance, 1));
  CHECK_FALSE(instance.get_type().find_method("missing").invoke(instance));
}

TEST_CASE("meta api - const instance is read only", "[meta][api]") {
  const caors::error status =
      caors::registration::type_<meta_api_const_owner>("caors.test.meta.api.const_owner")
          .meta()
          .property("health", &meta_api_const_owner::health)
          .method("add_health", &meta_api_const_owner::add_health)
          .method("read_health", &meta_api_const_owner::read_health)
          .commit();
  CHECK_FALSE(status);

  meta_api_const_owner owner{};
  const meta_api_const_owner& readonly = owner;

  auto instance = caors::meta::make_any_ref(std::as_const(readonly));
  REQUIRE(instance);
  CHECK_FALSE(instance.writable());

  const caors::meta::value health = instance.get_type().find_property("health").get_value(instance);
  REQUIRE(health.is_i64());
  CHECK(health.as_i64() == 7);

  const auto health_ref = instance.get_type().find_property("health").get_ref(instance);
  REQUIRE(health_ref.valid());
  CHECK_FALSE(health_ref.writable());
  CHECK(health_ref.try_get<int>() != nullptr);
  static_assert(std::is_same_v<decltype(health_ref.try_cast<int>()), const int*>);

  static_assert(!std::is_convertible_v<decltype(instance), caors::meta::any_ref>);
  CHECK(owner.health == 7);

  const caors::meta::invoke_value_result readonly_result =
      instance.get_type().find_method("read_health").invoke(instance);
  REQUIRE(readonly_result.has_value());
  REQUIRE(readonly_result.value().is_i64());
  CHECK(readonly_result.value().as_i64() == 7);

  int delta = 5;
  std::array<caors::argument, 1> arguments{caors::arg(delta)};
  CHECK_FALSE(instance.get_type()
                  .find_method("add_health")
                  .invoke_result_of(instance, std::span<const caors::argument>{arguments.data(),
                                                                               arguments.size()}));
  CHECK(owner.health == 7);
}
