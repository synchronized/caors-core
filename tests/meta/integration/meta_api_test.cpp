// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta.h"
#include "caors/meta/cap/enumeration.h"
#include "caors/meta/registration.h"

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
  caors::meta::registry_builder registry_builder;
  const caors::error status = registry_builder.type<meta_api_actor>("caors.test.meta.api.actor")
                                  .property<&meta_api_actor::health>("health")
                                  .method<&meta_api_actor::add_health>("add_health")
                                  .commit();
  CHECK(status.ok());

  const auto registry_owner = registry_builder.build().value();
  const auto& registry = *registry_owner;
  caors::meta::type type = registry.find_type<meta_api_actor>();
  REQUIRE(type.valid());
  CHECK(type.name() == "caors.test.meta.api.actor");
  CHECK(type.id() == caors::type_id_of<meta_api_actor>());
  CHECK(type.size() == sizeof(meta_api_actor));
  CHECK(type.alignment() == alignof(meta_api_actor));
  CHECK(type.value_constructible());
  CHECK(type.properties().size() == 1);
  CHECK(type.methods().size() == 1);

  caors::meta::property property = type.find_property("health");
  REQUIRE(property.valid());

  meta_api_actor actor{};
  const caors::meta::any health = property.get_any(caors::meta::make_any_ref(type, actor));
  REQUIRE(health.try_cast<const int>() != nullptr);
  CHECK(*health.try_cast<const int>() == 7);
  CHECK(
      property.try_set_any(caors::meta::make_any_ref(type, actor), caors::meta::make_any<int>(11)));
  CHECK(actor.health == 11);

  caors::meta::method method = type.find_overloads("add_health").single();
  REQUIRE(method.valid());

  const auto input_1 = 5;
  std::array<caors::argument, 1> arguments{caors::arg(caors::meta::make_any_ref(
      caors::meta::resolve<decltype(input_1)>(*registry_owner), input_1))};
  const caors::meta::invoke_result result =
      method.invoke(caors::meta::make_any_ref(type, actor), arguments);
  REQUIRE(result.has_value());
  REQUIRE(result.try_cast<const int>() != nullptr);
  CHECK(*result.try_cast<const int>() == 16);
  CHECK(actor.health == 16);
}

TEST_CASE("meta api - cached property and method handles support hot loops", "[meta][api]") {
  caors::meta::registry_builder registry_builder;
  const caors::error status =
      registry_builder.type<meta_api_cached_owner>("caors.test.meta.api.cached_owner")
          .property<&meta_api_cached_owner::health>("health")
          .method<&meta_api_cached_owner::add_health>("add_health")
          .commit();
  CHECK(status.ok());

  const auto registry_owner = registry_builder.build().value();
  const auto& registry = *registry_owner;
  const caors::meta::type type = registry.find_type<meta_api_cached_owner>();
  REQUIRE(type);

  const caors::meta::property health = type.find_property("health");
  const caors::meta::overload_set add_health = type.find_overloads("add_health");
  REQUIRE(health);
  REQUIRE(add_health);

  meta_api_cached_owner owner{};
  const auto instance = caors::meta::make_any_ref(type, owner);

  for (int index = 0; index < 3; ++index) {
    REQUIRE(health.try_set_any(instance, caors::meta::make_any<int>(index)));
    const caors::meta::any current = health.get_any(instance);
    REQUIRE(current.try_cast<const int>() != nullptr);
    CHECK(*current.try_cast<const int>() == index);

    const auto input_1 = 1;
    std::array<caors::argument, 1> arguments{caors::arg(caors::meta::make_any_ref(
        caors::meta::resolve<decltype(input_1)>(*registry_owner), input_1))};
    const caors::meta::invoke_result result = add_health.invoke(instance, arguments);
    REQUIRE(result.has_value());
    REQUIRE(result.try_cast<const int>() != nullptr);
    CHECK(*result.try_cast<const int>() == index + 1);
  }
}

TEST_CASE("meta api - enum builder registers enum type", "[meta][api]") {
  caors::meta::registry_builder registry_builder;
  const caors::error status =
      registry_builder.type<meta_api_state>("caors.test.meta.api.state").commit();
  CHECK(status.ok());

  const auto registry_owner = registry_builder.build().value();
  const auto& registry = *registry_owner;
  caors::meta::type type = registry.find_type<meta_api_state>();
  REQUIRE(type.valid());
  CHECK(type.name() == "caors.test.meta.api.state");
  CHECK(type.capability<caors::meta::cap::enumeration>());
}

TEST_CASE("meta api - instance reads writes and calls reflected members", "[meta][api]") {
  caors::meta::registry_builder registry_builder;
  const caors::error status =
      registry_builder.type<meta_api_instance_owner>(meta_api_instance_owner::registered_name)
          .property<&meta_api_instance_owner::health>("health")
          .method<&meta_api_instance_owner::add_health>("add_health")
          .method<&meta_api_instance_owner::read_health>("read_health")
          .commit();
  CHECK(status.ok());

  meta_api_instance_owner owner{};
  const auto registry_owner = registry_builder.build().value();
  const auto& registry = *registry_owner;
  auto instance = caors::meta::make_any_ref(registry.find_type<meta_api_instance_owner>(), owner);
  REQUIRE(instance);
  CHECK(instance.get_type().name() == meta_api_instance_owner::registered_name);
  CHECK(instance.get_type().properties().size() == 1);
  CHECK(instance.get_type().methods().size() == 2);
  CHECK(instance.get_type().properties().at(0).name() == "health");
  CHECK(instance.get_type().methods().at(1).valid());

  const caors::meta::any health = instance.get_type().find_property("health").get_any(instance);
  REQUIRE(health.try_cast<const int>() != nullptr);
  CHECK(*health.try_cast<const int>() == 7);

  CHECK(instance.get_type().find_property("health").try_set_any(instance,
                                                                caors::meta::make_any<int>(11)));
  CHECK(owner.health == 11);

  const auto delta = 5;
  caors::meta::invoke_result result =
      instance.get_type()
          .find_overloads("add_health")
          .invoke(instance, std::array{caors::arg(caors::meta::make_any_ref(
                                caors::meta::resolve<decltype(delta)>(*registry_owner), delta))});
  REQUIRE(result.has_value());
  REQUIRE(result.try_cast<const int>() != nullptr);
  CHECK(*result.try_cast<const int>() == 16);
  CHECK(owner.health == 16);
}

TEST_CASE("meta api - instance handles invalid and missing members", "[meta][api]") {
  caors::meta::registry_builder registry_builder;
  caors::meta::any_ref invalid{};
  CHECK_FALSE(invalid);
  CHECK_FALSE(invalid.get_type());
  CHECK(invalid.get_type().properties().size() == 0);
  CHECK(invalid.get_type().methods().size() == 0);
  CHECK_FALSE(invalid.get_type().find_property("missing"));
  CHECK_FALSE(invalid.get_type().find_overloads("missing"));
  CHECK_FALSE(invalid.get_type().find_property("missing").get_any(invalid));
  CHECK_FALSE(invalid.get_type().find_property("missing").get_ref(invalid));
  CHECK_FALSE(invalid.get_type().find_property("missing").try_set_any(
      invalid, caors::meta::make_any<int>(1)));
  CHECK_FALSE(invalid.get_type().find_overloads("missing").invoke(invalid));

  meta_api_instance_owner owner{};
  const auto registry_owner = registry_builder.build().value();
  const auto& registry = *registry_owner;
  auto instance = caors::meta::make_any_ref(registry.find_type<meta_api_instance_owner>(), owner);
  CHECK_FALSE(instance.get_type().find_property("missing"));
  CHECK_FALSE(instance.get_type().find_overloads("missing"));
  CHECK_FALSE(instance.get_type().find_property("missing").get_any(instance));
  CHECK_FALSE(instance.get_type().find_property("missing").get_ref(instance));
  CHECK_FALSE(instance.get_type().find_property("missing").try_set_any(
      instance, caors::meta::make_any<int>(1)));
  CHECK_FALSE(instance.get_type().find_overloads("missing").invoke(instance));
}

TEST_CASE("meta api - const instance is read only", "[meta][api]") {
  caors::meta::registry_builder registry_builder;
  const caors::error status =
      registry_builder.type<meta_api_const_owner>("caors.test.meta.api.const_owner")
          .property<&meta_api_const_owner::health>("health")
          .method<&meta_api_const_owner::add_health>("add_health")
          .method<&meta_api_const_owner::read_health>("read_health")
          .commit();
  CHECK(status.ok());

  meta_api_const_owner owner{};
  const meta_api_const_owner& readonly = owner;

  const auto registry_owner = registry_builder.build().value();
  const auto& registry = *registry_owner;
  auto instance = caors::meta::make_any_ref(registry.find_type<meta_api_const_owner>(),
                                            std::as_const(readonly));
  REQUIRE(instance);
  CHECK_FALSE(instance.writable());

  const caors::meta::any health = instance.get_type().find_property("health").get_any(instance);
  REQUIRE(health.try_cast<const int>() != nullptr);
  CHECK(*health.try_cast<const int>() == 7);

  const auto health_ref = instance.get_type().find_property("health").get_ref(instance);
  REQUIRE(health_ref.valid());
  CHECK_FALSE(health_ref.writable());
  CHECK(health_ref.try_cast<const int>() != nullptr);
  static_assert(std::is_same_v<decltype(health_ref.try_cast<int>()), const int*>);

  static_assert(!std::is_convertible_v<decltype(instance), caors::meta::any_ref>);
  CHECK(owner.health == 7);

  const caors::meta::invoke_result readonly_result =
      instance.get_type().find_overloads("read_health").invoke(instance);
  REQUIRE(readonly_result.has_value());
  REQUIRE(readonly_result.try_cast<const int>() != nullptr);
  CHECK(*readonly_result.try_cast<const int>() == 7);

  int delta = 5;
  std::array<caors::argument, 1> arguments{caors::arg(
      caors::meta::make_any_ref(caors::meta::resolve<decltype(delta)>(*registry_owner), delta))};
  CHECK_FALSE(
      instance.get_type()
          .find_overloads("add_health")
          .invoke(instance, std::span<const caors::argument>{arguments.data(), arguments.size()}));
  CHECK(owner.health == 7);
}
