// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：meta_tuple_variant_view_std_pair_view_exposes_first_and_second_values_test.cpp

#include "caors/meta/cap/variant.h"
#include "caors/meta/cap/variant/model.h"
#include "caors/meta/cap/variant/std.h"
#include "meta_property_test_support.h"
#include <concepts>
#include <variant>

#include "caors/meta/cap/tuple.h"

using namespace test_meta;

TEST_CASE("可写 variant 中的只读分支仍可读取", "[meta][variant]") {
  std::variant<const int, double> value{std::in_place_index<0>, 42};
  using traits = caors::meta::cap::variant_traits<decltype(value)>;
  static_assert(std::same_as<decltype(traits::alternative<0>(value)), const int*>);
  static_assert(std::same_as<decltype(traits::alternative<1>(value)), double*>);
  CHECK(traits::alternative<0>(value) == std::get_if<0>(&value));
  CHECK(traits::alternative<1>(value) == nullptr);

  namespace cap = caors::meta::cap;
  const auto binding = cap::model<cap::variant, traits>::make();
  REQUIRE(binding.ops.value_const);
  REQUIRE(binding.ops.value);
  CHECK(binding.ops.value_const(&value, 0) == std::get_if<0>(&value));
  CHECK(binding.ops.value(&value, 0) == nullptr);
  value.emplace<1>(1.5);
  CHECK(binding.ops.value(&value, 1) == std::get_if<1>(&value));
  CHECK(binding.ops.value(&value, 2) == nullptr);
}

TEST_CASE("meta - std pair property view exposes first and second values", "[meta]") {
  caors::meta::registry_builder registry_builder;
  REQUIRE(registry_builder.type<pair_holder>("caors.test.meta.pair_holder")
              .property<&pair_holder::value>("value")
              .commit()
              .ok());

  const auto registry_owner = registry_builder.build().value();
  const auto& registry = *registry_owner;
  auto reflected = registry.find_type("caors.test.meta.pair_holder");
  REQUIRE(reflected);

  auto value = reflected.find_property("value");
  REQUIRE(value);
  CHECK(value.get_type().capability<caors::meta::cap::tuple>());
  CHECK(value.get_type().name() == "std.pair<i32,caors.string>");
  CHECK(value.get_type().capability<caors::meta::cap::tuple>().element_type(0).id() ==
        registered_type_id(registry, "i32"));
  CHECK(value.get_type().capability<caors::meta::cap::tuple>().element_type(0).name() == "i32");
  CHECK(value.get_type().capability<caors::meta::cap::tuple>().element_type(1).id() ==
        registered_type_id(registry, "caors.string"));
  CHECK(value.get_type().capability<caors::meta::cap::tuple>().element_type(1).name() ==
        "caors.string");
  CHECK(value.get_type().capability<caors::meta::cap::tuple>().element_type(1).id() ==
        registered_type_id(registry, "caors.string"));

  pair_holder instance{{7, caors::string{"seven"}}};
  auto pair = value.get_ref(caors::meta::make_any_ref(reflected, instance))
                  .capability<caors::meta::cap::tuple, caors::meta::cap::access::read_write>()
                  .value();
  REQUIRE(pair.valid());
  CHECK(pair.writable());
  CHECK(pair.get_type().capability<caors::meta::cap::tuple>().element_type(0).id() ==
        registered_type_id(registry, "i32"));
  CHECK(pair.get_type().capability<caors::meta::cap::tuple>().element_type(1).id() ==
        registered_type_id(registry, "caors.string"));

  caors::any_ref first = pair.at(0);
  REQUIRE(first.valid());
  CHECK(first.try_set(9));

  caors::any_ref second = pair.at(1);
  REQUIRE(second.valid());
  CHECK(second.try_set(caors::string{"nine"}));

  CHECK(instance.value.first == 9);
  CHECK(instance.value.second == "nine");
}

// 原测试文件：meta_tuple_variant_view_std_tuple_view_exposes_indexed_elements_test.cpp

#include "meta_property_test_support.h"

#include "caors/meta/cap/tuple.h"

using namespace test_meta;

TEST_CASE("meta - std tuple property view exposes indexed elements", "[meta]") {
  caors::meta::registry_builder registry_builder;
  REQUIRE(registry_builder.type<tuple_holder>("caors.test.meta.tuple_holder")
              .property<&tuple_holder::value>("value")
              .commit()
              .ok());

  const auto registry_owner = registry_builder.build().value();
  const auto& registry = *registry_owner;
  auto reflected = registry.find_type("caors.test.meta.tuple_holder");
  REQUIRE(reflected);

  auto value = reflected.find_property("value");
  REQUIRE(value);
  CHECK(value.get_type().capability<caors::meta::cap::tuple>());
  CHECK(value.get_type().name() == "std.tuple<i32,caors.string,f32>");

  tuple_holder instance{std::tuple<int, caors::string, float>{7, caors::string{"seven"}, 1.5F}};
  auto tuple = value.get_ref(caors::meta::make_any_ref(reflected, instance))
                   .capability<caors::meta::cap::tuple, caors::meta::cap::access::read_write>()
                   .value();
  REQUIRE(tuple.valid());
  CHECK(tuple.writable());
  CHECK(tuple.size() == 3);

  REQUIRE(tuple.get_type().capability<caors::meta::cap::tuple>().element_type(0));
  REQUIRE(tuple.get_type().capability<caors::meta::cap::tuple>().element_type(1));
  REQUIRE(tuple.get_type().capability<caors::meta::cap::tuple>().element_type(2));
  CHECK(tuple.get_type().capability<caors::meta::cap::tuple>().element_type(0).id() ==
        registered_type_id(registry, "i32"));
  CHECK(tuple.get_type().capability<caors::meta::cap::tuple>().element_type(1).id() ==
        registered_type_id(registry, "caors.string"));
  CHECK(tuple.get_type().capability<caors::meta::cap::tuple>().element_type(2).id() ==
        registered_type_id(registry, "f32"));
  CHECK(tuple.get_type().capability<caors::meta::cap::tuple>().element_type(1).name() ==
        "caors.string");

  caors::any_ref first = tuple.at(0);
  caors::any_ref second = tuple.at(1);
  caors::any_ref third = tuple.at(2);
  REQUIRE(first.valid());
  REQUIRE(second.valid());
  REQUIRE(third.valid());

  CHECK(first.try_set(9));
  CHECK(second.try_set(caors::string{"nine"}));
  CHECK(third.try_set(2.5F));

  CHECK(std::get<0>(instance.value) == 9);
  CHECK(std::get<1>(instance.value) == "nine");
  CHECK(std::get<2>(instance.value) == 2.5F);
}

// 原测试文件：meta_tuple_variant_view_std_variant_view_exposes_active_alternative_test.cpp

#include "meta_property_test_support.h"

#include "caors/meta/cap/tuple.h"

using namespace test_meta;

TEST_CASE("meta - std variant property view exposes active alternative", "[meta]") {
  caors::meta::registry_builder registry_builder;
  REQUIRE(registry_builder.type<variant_holder>("caors.test.meta.variant_holder")
              .property<&variant_holder::value>("value")
              .commit()
              .ok());

  const auto registry_owner = registry_builder.build().value();
  const auto& registry = *registry_owner;
  auto reflected = registry.find_type("caors.test.meta.variant_holder");
  REQUIRE(reflected);

  auto value = reflected.find_property("value");
  REQUIRE(value);
  CHECK(value.get_type().capability<caors::meta::cap::variant>());
  CHECK(value.get_type().name() == "std.variant<i32,caors.string,f32>");

  variant_holder instance{std::variant<int, caors::string, float>{7}};
  namespace cap = caors::meta::cap;
  auto host = value.get_ref(caors::meta::make_any_ref(reflected, instance));
  auto facade = host.get_type().capability<cap::variant>();
  auto variant = facade.bind<cap::access::read_write>(host).value();
  REQUIRE(variant.valid());
  CHECK(variant.writable());
  CHECK(facade.alternative_count() == 3);

  REQUIRE(variant.index().has_value());
  CHECK(*variant.index() == 0);
  REQUIRE(facade.alternative_type(0));
  REQUIRE(facade.alternative_type(1));
  REQUIRE(facade.alternative_type(2));
  CHECK(facade.alternative_type(0).id() == registered_type_id(registry, "i32"));
  CHECK(facade.alternative_type(1).id() == registered_type_id(registry, "caors.string"));
  CHECK(facade.alternative_type(2).id() == registered_type_id(registry, "f32"));
  CHECK(facade.alternative_type(1).name() == "caors.string");
  CHECK(variant.value().get_type().id() == registered_type_id(registry, "i32"));

  caors::any_ref active = variant.value().try_borrow();
  REQUIRE(active.valid());
  CHECK(active.try_set(9));
  CHECK(std::get<int>(instance.value) == 9);

  auto candidate = caors::meta::make_any(facade.alternative_type(1));
  REQUIRE(candidate);
  REQUIRE(variant.emplace(1, std::move(candidate)));
  REQUIRE(variant.index().has_value());
  CHECK(*variant.index() == 1);
  CHECK(variant.value().get_type().name() == "caors.string");

  active = variant.value().try_borrow();
  REQUIRE(active.valid());
  CHECK(active.try_set(caors::string{"nine"}));
  CHECK(std::get<caors::string>(instance.value) == "nine");
}

TEST_CASE("重复原生类型按分支下标定位，切回时重新借用", "[meta][capability]") {
  namespace cap = caors::meta::cap;
  std::variant<int, int> source(std::in_place_index<0>, 4);
  auto host = caors::meta::make_any_ref(source);
  auto view = host.capability<cap::variant, cap::access::read_write>();
  REQUIRE(view);
  auto facade = host.get_type().capability<cap::variant>();
  CHECK(facade.alternative_count() == 2);
  CHECK(facade.alternative_type(0).same_context_type(facade.alternative_type(1)));
  auto first = view->value();
  auto second = view->alternative(1);
  CHECK(first.available());
  CHECK_FALSE(second.available());
  auto candidate = caors::meta::make_any<int>(8);
  CHECK_FALSE(view->emplace(2, std::move(candidate)));
  REQUIRE(candidate);
  REQUIRE(view->emplace(1, std::move(candidate)));
  CHECK_FALSE(candidate);
  CHECK(view->index() == 1);
  CHECK_FALSE(first.available());
  CHECK(second.try_borrow().data() == std::get_if<1>(&source));
  CHECK_FALSE(view->as_const().value().try_borrow_const().writable());
  source.emplace<0>(12);
  CHECK(first.try_borrow().data() == std::get_if<0>(&source));
  CHECK_FALSE(second.available());
}

#if CAORS_HAS_EXCEPTIONS
namespace {
struct failed_alternative {
  explicit failed_alternative(bool reject = false) : reject_move(reject) {}
  failed_alternative(const failed_alternative&) = delete;
  failed_alternative(failed_alternative&& other) : reject_move(other.reject_move) {
    if (reject_move)
      throw 1;
  }
  failed_alternative& operator=(failed_alternative&&) = default;
  bool reject_move;
};
}
TEST_CASE("失败的分支移动使 valueless 可见", "[meta][capability]") {
  namespace cap = caors::meta::cap;
  using native = std::variant<int, failed_alternative>;
  native source(std::in_place_index<0>, 7), incoming(std::in_place_index<1>, true);
  auto view = caors::meta::make_any_ref(source).capability<cap::variant>();
  REQUIRE(view);
  auto old = view->value();
  REQUIRE_THROWS(source = std::move(incoming));
  REQUIRE(source.valueless_by_exception());
  CHECK_FALSE(view->index().has_value());
  CHECK_FALSE(view->value().valid());
  CHECK_FALSE(old.available());
}
#endif

TEST_CASE("不可安装的候选使通用分支适配仅提供只读元素", "[meta][capability]") {
  struct stationary {
    stationary() = default;
    stationary(const stationary&) = delete;
    stationary(stationary&&) = delete;
  };
  namespace cap = caors::meta::cap;
  std::variant<int, stationary> host;
  auto view = caors::meta::make_any_ref(host).capability<cap::variant, cap::access::read_write>();
  REQUIRE(view);
  CHECK(view->value().readable());
  CHECK_FALSE(view->value().borrowable());
  auto candidate = caors::meta::make_any<int>(17);
  CHECK_FALSE(view->emplace(0, std::move(candidate)));
  CHECK(candidate);
}
