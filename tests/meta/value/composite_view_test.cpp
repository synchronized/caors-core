// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：value_view_creates_pair_views_for_registered_pair_values_test.cpp

#include "caors/meta/cap/sequence.h"
#include "caors/meta/cap/tuple.h"
#include "caors/meta/cap/variant.h"
#include "meta_value_test_common.h"

using namespace caors::tests::meta_value;

TEST_CASE("meta any_ref - creates pair views from static type data", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  require_value_test_meta(test_registry_builder);

  std::pair<int, int> value{3, 5};

  caors::any_ref reference = caors::meta::make_any_ref(value);
  REQUIRE(reference.valid());

  auto pair =
      reference.capability<caors::meta::cap::tuple, caors::meta::cap::access::read_write>().value();
  REQUIRE(pair.valid());
  CHECK(pair.is_mutable());
  const caors::type_id int_type = caors::meta::make_any<int>(0).get_type().id();
  CHECK(pair.get_type().capability<caors::meta::cap::tuple>().element_type(0).id() == int_type);
  CHECK(pair.get_type().capability<caors::meta::cap::tuple>().element_type(1).id() == int_type);
  CHECK(pair.get_type().capability<caors::meta::cap::tuple>().element_type(0).id() == int_type);
  CHECK(pair.get_type().capability<caors::meta::cap::tuple>().element_type(1).id() == int_type);

  caors::any_ref first = pair.at(0);
  caors::any_ref second = pair.at(1);
  REQUIRE(first.valid());
  REQUIRE(second.valid());

  CHECK(first.try_set(7));
  CHECK(second.try_set(11));
  CHECK(value.first == 7);
  CHECK(value.second == 11);
}

// 原测试文件：value_view_creates_sequence_views_for_registered_span_values_test.cpp

#include "meta_value_test_common.h"

using namespace caors::tests::meta_value;

TEST_CASE("meta any_ref - creates sequence views from static span type data", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  require_value_test_meta(test_registry_builder);

  std::array<int, 3> storage{3, 5, 8};
  std::span<int> value{storage};

  caors::any_ref reference = caors::meta::make_any_ref(value);
  REQUIRE(reference.valid());

  auto sequence =
      reference.capability<caors::meta::cap::sequence, caors::meta::cap::access::read_write>()
          .value();
  REQUIRE(sequence.valid());
  CHECK(sequence.is_mutable());
  CHECK(sequence.get_type().capability<caors::meta::cap::sequence>().element_type().id() ==
        caors::meta::make_any<int>(0).get_type().id());

  CHECK(sequence.size() == 3);

  caors::any_ref second = sequence.at(1).try_borrow();
  REQUIRE(second.valid());
  CHECK(second.try_set(13));
  CHECK(storage[1] == 13);
  CHECK(sequence.size() == 3);
  CHECK_FALSE(sequence.erase(2));
}

// 原测试文件：value_view_creates_tuple_views_for_registered_tuple_values_test.cpp

#include "meta_value_test_common.h"

using namespace caors::tests::meta_value;

TEST_CASE("meta any_ref - creates tuple views from static type data", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  require_value_test_meta(test_registry_builder);

  std::tuple<int, int, caors::string> value{3, 5, caors::string{"five"}};

  caors::any_ref reference = caors::meta::make_any_ref(value);
  REQUIRE(reference.valid());

  auto tuple =
      reference.capability<caors::meta::cap::tuple, caors::meta::cap::access::read_write>().value();
  REQUIRE(tuple.valid());
  CHECK(tuple.is_mutable());
  CHECK(tuple.size() == 3);
  REQUIRE(tuple.get_type().capability<caors::meta::cap::tuple>().element_type(0));
  CHECK(tuple.get_type().capability<caors::meta::cap::tuple>().element_type(0).id() ==
        caors::meta::make_any<int>(0).get_type().id());
  CHECK(tuple.get_type().capability<caors::meta::cap::tuple>().element_type(2).name() ==
        "caors.string");

  caors::any_ref first = tuple.at(0);
  caors::any_ref second = tuple.at(1);
  caors::any_ref third = tuple.at(2);
  REQUIRE(first.valid());
  REQUIRE(second.valid());
  REQUIRE(third.valid());

  CHECK(first.try_set(7));
  CHECK(second.try_set(11));
  CHECK(third.try_set(caors::string{"eleven"}));
  CHECK(std::get<0>(value) == 7);
  CHECK(std::get<1>(value) == 11);
  CHECK(std::get<2>(value) == "eleven");
}

// 原测试文件：value_view_creates_variant_views_for_registered_variant_values_test.cpp

#include "meta_value_test_common.h"

using namespace caors::tests::meta_value;

TEST_CASE("meta any_ref - creates variant views from static type data", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  require_value_test_meta(test_registry_builder);

  std::variant<int, caors::string> value{3};

  caors::any_ref reference = caors::meta::make_any_ref(value);
  REQUIRE(reference.valid());

  namespace cap = caors::meta::cap;
  auto facade = reference.get_type().capability<cap::variant>();
  auto variant = facade.bind<cap::access::read_write>(reference).value();
  REQUIRE(variant.valid());
  CHECK(variant.is_mutable());
  CHECK(facade.alternative_count() == 2);
  REQUIRE(variant.index().has_value());
  CHECK(*variant.index() == 0);
  REQUIRE(facade.alternative_type(1));
  CHECK(facade.alternative_type(1).id() == caors::meta::make_any<caors::string>().get_type().id());

  caors::any_ref active = variant.value().try_borrow();
  REQUIRE(active.valid());
  CHECK(active.try_set(7));
  CHECK(std::get<int>(value) == 7);

  auto candidate = caors::meta::make_any(facade.alternative_type(1));
  REQUIRE(candidate);
  REQUIRE(variant.emplace(1, std::move(candidate)));
  CHECK(variant.value().get_type().id() == caors::meta::make_any<caors::string>().get_type().id());
  CHECK(variant.value().get_type().name() == "caors.string");
  active = variant.value().try_borrow();
  REQUIRE(active.valid());
  CHECK(active.try_set(caors::string{"seven"}));
  CHECK(std::get<caors::string>(value) == "seven");
}

// 原测试文件：value_view_keeps_readonly_span_views_immutable_test.cpp

#include "meta_value_test_common.h"

using namespace caors::tests::meta_value;

TEST_CASE("meta any_ref - keeps readonly span views immutable", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  require_value_test_meta(test_registry_builder);

  std::array<int, 3> storage{3, 5, 8};
  std::span<int> value{storage};

  auto reference = caors::meta::make_any_ref(std::as_const(value));
  REQUIRE(reference.valid());
  CHECK_FALSE(reference.writable());

  auto sequence = reference.capability<caors::meta::cap::sequence>().value();
  REQUIRE(sequence.valid());
  CHECK_FALSE(sequence.is_mutable());

  auto second = sequence.at(1).try_borrow_const();
  REQUIRE(second.valid());
  CHECK_FALSE(second.writable());
  static_assert(std::same_as<decltype(second.try_cast<int>()), const int*>);
  CHECK(storage[1] == 5);
}

namespace {
struct local_element {
  int value = 0;
};
} // namespace

TEST_CASE("显式位置视图保留局部注册表和只读元素", "[meta]") {
  caors::meta::registry_builder registry_builder;
  REQUIRE(registry_builder.type<local_element>("local.position_element").commit().ok());
  std::pair<const local_element, int> pair{{7}, 3};
  const auto registry_owner = registry_builder.build().value();
  const auto& registry = *registry_owner;
  auto pair_ref = caors::meta::make_any_ref(caors::meta::resolve<decltype(pair)>(registry), pair);
  auto pair_view =
      pair_ref.capability<caors::meta::cap::tuple, caors::meta::cap::access::read_write>().value();
  REQUIRE(pair_view);
  CHECK_FALSE(pair_view.at(0));
  auto first = pair_view.as_const().at(0);
  CHECK(first.data() == &pair.first);
  CHECK_FALSE(first.writable());
  CHECK(first.get_type().name() == "local.position_element");
  CHECK(pair_view.at(1).writable());

  std::tuple<const local_element, int> tuple{local_element{2}, 5};
  auto tuple_ref =
      caors::meta::make_any_ref(caors::meta::resolve<decltype(tuple)>(registry), tuple);
  auto tuple_view =
      tuple_ref.capability<caors::meta::cap::tuple, caors::meta::cap::access::read_write>().value();
  REQUIRE(tuple_view);
  CHECK_FALSE(tuple_view.at(0));
  auto element = tuple_view.as_const().at(0);
  CHECK(element.data() == &std::get<0>(tuple));
  CHECK_FALSE(element.writable());
  CHECK(element.get_type().name() == "local.position_element");
  CHECK(tuple_view.at(1).writable());
}
