// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "meta_value_test_common.h"

using namespace caors::tests::meta_value;

namespace {

struct runtime_value_actor {
  int hp = 10;
  double speed = 2.5;
  caors::string label = "actor";
  caors::string_name tag{"caors.test.meta.value.tag"};

  int add(int value) {
    hp += value;
    return hp;
  }

  double multiply(double value) const { return value * speed; }

  caors::string append_label(caors::string prefix) const {
    prefix += label;
    return prefix;
  }

  caors::string_name tag_name() const noexcept { return tag; }

  int& ref() noexcept { return hp; }
};

} // namespace

TEST_CASE("meta value - integrates with property and method runtime APIs", "[meta]") {
  caors::meta::registry_builder registry_builder;
  REQUIRE(type_result_ok(
      registry_builder.type<runtime_value_actor>("caors.test.meta.runtime_value_actor")
          .property<&runtime_value_actor::hp>("hp")
          .property<&runtime_value_actor::speed>("speed")
          .property<&runtime_value_actor::label>("label")
          .property<&runtime_value_actor::tag>("tag")
          .method<&runtime_value_actor::add>("add")
          .method<&runtime_value_actor::multiply>("multiply")
          .method<&runtime_value_actor::append_label>("append_label")
          .method<&runtime_value_actor::tag_name>("tag_name")
          .method<&runtime_value_actor::ref>("ref")
          .commit()));

  const auto registry_owner = registry_builder.build().value();
  const auto& registry = *registry_owner;
  const caors::meta::type reflected = registry.find_type("caors.test.meta.runtime_value_actor");
  REQUIRE(reflected);

  runtime_value_actor actor{};
  auto instance = caors::meta::make_any_ref(reflected, actor);

  const caors::meta::property hp = reflected.find_property("hp");
  REQUIRE(hp);

  caors::meta::any hp_value = hp.get_any(instance);
  REQUIRE(hp_value.try_cast<const int>() != nullptr);
  CHECK(*hp_value.try_cast<const int>() == 10);

  const caors::meta::property speed = reflected.find_property("speed");
  REQUIRE(speed);
  caors::meta::any speed_value = speed.get_any(instance);
  REQUIRE(speed_value.try_cast<const double>() != nullptr);
  CHECK(*speed_value.try_cast<const double>() == 2.5);

  const caors::meta::property label = reflected.find_property("label");
  REQUIRE(label);
  caors::meta::any label_value = label.get_any(instance);
  REQUIRE(label_value.try_cast<const caors::string>());
  CHECK(*label_value.try_cast<const caors::string>() == "actor");

  const caors::meta::property tag = reflected.find_property("tag");
  REQUIRE(tag);
  caors::meta::any tag_value = tag.get_any(instance);
  REQUIRE(tag_value.try_cast<const caors::string_name>());
  CHECK(tag_value.try_cast<const caors::string_name>()->view() == "caors.test.meta.value.tag");

  CHECK(hp.try_set_any(instance, caors::meta::make_any<int>(12)));
  CHECK(actor.hp == 12);
  CHECK(instance.get_type().find_property("hp").try_set_any(instance,
                                                            caors::meta::make_any<int>(14)));
  CHECK(actor.hp == 14);

  const auto input_1 = 6;
  std::array<caors::argument, 1> arguments{caors::arg(caors::meta::make_any_ref(
      caors::meta::resolve<decltype(input_1)>(*registry_owner), input_1))};
  caors::meta::invoke_result add_result = reflected.find_overloads("add").invoke(instance, arguments);
  REQUIRE(add_result);
  REQUIRE(add_result.has_value());
  REQUIRE(add_result.try_cast<const int>() != nullptr);
  CHECK(*add_result.try_cast<const int>() == 20);

  const auto multiplier = 4.0;
  caors::meta::invoke_result multiply_result =
      instance.get_type()
          .find_overloads("multiply")
          .invoke(instance,
                  std::array{caors::arg(caors::meta::make_any_ref(
                      caors::meta::resolve<decltype(multiplier)>(*registry_owner), multiplier))});
  REQUIRE(multiply_result);
  REQUIRE(multiply_result.has_value());
  REQUIRE(multiply_result.try_cast<const double>() != nullptr);
  CHECK(*multiply_result.try_cast<const double>() == 10.0);

  const caors::string prefix = "runtime-";
  caors::meta::invoke_result label_result =
      instance.get_type()
          .find_overloads("append_label")
          .invoke(instance, std::array{caors::arg(caors::meta::make_any_ref(
                                caors::meta::resolve<decltype(prefix)>(*registry_owner), prefix))});
  REQUIRE(label_result);
  REQUIRE(label_result.has_value());
  REQUIRE(label_result.try_cast<const caors::string>() != nullptr);
  CHECK(*label_result.try_cast<const caors::string>() == "runtime-actor");

  caors::meta::invoke_result tag_result =
      instance.get_type().find_overloads("tag_name").invoke(instance);
  REQUIRE(tag_result);
  REQUIRE(tag_result.has_value());
  REQUIRE(tag_result.try_cast<const caors::string_name>() != nullptr);
  CHECK(tag_result.try_cast<const caors::string_name>()->view() == "caors.test.meta.value.tag");

  caors::meta::invoke_result ref_result = instance.get_type().find_overloads("ref").invoke(instance);
  REQUIRE(ref_result);
  REQUIRE(ref_result.has_reference());
  caors::meta::any_ref ref = ref_result.ref();
  REQUIRE(ref);
  int* mutable_hp = ref.try_cast<int>();
  REQUIRE(mutable_hp != nullptr);
  *mutable_hp = 31;
  CHECK(actor.hp == 31);
}
