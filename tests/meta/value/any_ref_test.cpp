// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：meta_any_ref_view_test.cpp

#include "caors/containers/unordered_map.h"
#include "caors/containers/unordered_set.h"
#include "caors/containers/vector.h"
#include "caors/meta/argument.h"
#include "caors/meta/cap/associative.h"
#include "caors/meta/cap/sequence.h"
#include "caors/meta/cap/set.h"
#include "meta_property_test_support.h"

using namespace test_meta;

TEST_CASE("meta any_ref - validates explicit runtime types and pointer constness", "[meta]") {
  int mutable_value = 42;
  const int readonly_value = 7;

  const caors::meta::type int_type = caors::meta::resolve<int>();
  const caors::meta::type float_type = caors::meta::resolve<float>();

  const caors::any_ref mutable_ref = caors::meta::make_any_ref(int_type, mutable_value);
  REQUIRE(mutable_ref);
  CHECK(mutable_ref.writable());
  CHECK(mutable_ref.try_cast<const int>() == &mutable_value);

  const caors::const_any_ref readonly_ref = caors::meta::make_any_ref(int_type, readonly_value);
  REQUIRE(readonly_ref);
  CHECK_FALSE(readonly_ref.writable());
  CHECK(readonly_ref.try_cast<const int>() == &readonly_value);
  static_assert(std::same_as<decltype(mutable_ref.try_cast<int>()), int*>);
  static_assert(std::same_as<decltype(mutable_ref.try_cast<const int>()), const int*>);

  const auto writable_arg = caors::arg(mutable_ref);
  const auto readonly_arg = caors::arg(readonly_ref);
  CHECK(writable_arg.try_cast<int>() == &mutable_value);
  CHECK(writable_arg.try_cast<const int>() == &mutable_value);
  CHECK(readonly_arg.try_cast<const int>() == &readonly_value);
  CHECK(readonly_arg.try_cast<int>() == nullptr);
  CHECK(writable_arg.try_cast<float>() == nullptr);
  CHECK(caors::meta::argument{}.try_cast<const int>() == nullptr);
  static_assert(std::same_as<decltype(readonly_ref.try_cast<int>()), const int*>);

  CHECK_FALSE(caors::meta::make_any_ref(float_type, mutable_value));
  CHECK_FALSE(caors::meta::make_any_ref(caors::meta::type{}, readonly_value));
}

TEST_CASE("meta - container views can be created from any_ref", "[meta]") {
  caors::vector<int> scores{};
  caors::any_ref scores_ref = caors::meta::make_any_ref(scores);
  REQUIRE(scores_ref.valid());

  auto sequence =
      scores_ref.capability<caors::meta::cap::sequence, caors::meta::cap::access::read_write>()
          .value();
  CHECK(sequence.valid());
  CHECK(sequence.writable());
  CHECK(sequence.insert(sequence.size(), caors::meta::make_any<int>(10)));
  CHECK(sequence.insert(sequence.size(), caors::meta::make_any<int>(20)));
  CHECK(scores.size() == 2);
  caors::any_ref second_score = sequence.at(1).try_borrow();
  REQUIRE(second_score.valid());
  CHECK(second_score.try_set(25));
  CHECK(scores[1] == 25);

  caors::unordered_set<int> ids{};
  caors::any_ref ids_ref = caors::meta::make_any_ref(ids);
  REQUIRE(ids_ref.valid());

  namespace cap = caors::meta::cap;
  auto set = ids_ref.capability<cap::set, cap::access::read_write>();
  REQUIRE(set);
  int k = 3;
  auto key = caors::meta::make_any_ref(k);
  CHECK(set->insert(key));
  CHECK(ids.contains(3));

  caors::unordered_map<int, int> values{};
  auto ref = caors::meta::make_any_ref(values);
  auto map = ref.capability<cap::associative, cap::access::read_write>();
  REQUIRE(map);
  REQUIRE(map->insert(key, caors::meta::make_any<int>(30)));
  CHECK(values.at(k) == 30);

  auto readonly = caors::meta::make_any_ref(std::as_const(values));
  CHECK(readonly.capability<cap::associative>());
  static_assert(std::same_as<decltype(readonly), caors::const_any_ref>);

  auto copied = caors::meta::make_any<decltype(values)>(values);
  auto copied_map = copied.borrow().capability<cap::associative, cap::access::read_write>();
  REQUIRE(copied_map);
  k = 5;
  REQUIRE(copied_map->insert(key, caors::meta::make_any<int>(50)));
  CHECK(copied_map->size() == 2);
  CHECK(map->size() == 1);
}
