// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：meta_any_ref_view_test.cpp

#include "caors/meta/cap/sequence.h"
#include "meta_property_test_support.h"

#include "caors/meta/value/associative_entry_ref.h"
#include "caors/meta/value/capabilities.h"

using namespace test_meta;

TEST_CASE("meta any_ref - validates explicit runtime types and pointer constness", "[meta]") {
  int mutable_value = 42;
  const int readonly_value = 7;

  const caors::meta::type int_type = caors::meta::resolve<int>();
  const caors::meta::type float_type = caors::meta::resolve<float>();

  const caors::any_ref mutable_ref = caors::any_ref::from(int_type, &mutable_value);
  REQUIRE(mutable_ref);
  CHECK(mutable_ref.writable());
  CHECK(mutable_ref.try_get<int>() == &mutable_value);

  const caors::any_ref readonly_ref = caors::any_ref::from(int_type, &readonly_value);
  REQUIRE(readonly_ref);
  CHECK_FALSE(readonly_ref.writable());
  CHECK(readonly_ref.try_get<int>() == &readonly_value);
  CHECK(readonly_ref.try_get_mutable<int>() == nullptr);

  CHECK_FALSE(caors::any_ref::from(float_type, &mutable_value));
  CHECK_FALSE(caors::any_ref::from(int_type, static_cast<int*>(nullptr)));
}

TEST_CASE("meta - container views can be created from any_ref", "[meta]") {
  caors::vector<int> scores{};
  caors::any_ref scores_ref = caors::any_ref::from(scores);
  REQUIRE(scores_ref.valid());

  auto sequence =
      scores_ref.capability<caors::meta::cap::sequence, caors::meta::cap::access::read_write>()
          .value();
  CHECK(sequence.valid());
  CHECK(sequence.is_mutable());
  CHECK(sequence.insert(sequence.size(), caors::any::from(10)));
  CHECK(sequence.insert(sequence.size(), caors::any::from(20)));
  CHECK(scores.size() == 2);
  caors::any_ref second_score = sequence.at(1).try_borrow();
  REQUIRE(second_score.valid());
  CHECK(second_score.try_set(25));
  CHECK(scores[1] == 25);

  caors::hash_set<int> ids{};
  caors::any_ref ids_ref = caors::any_ref::from(ids);
  REQUIRE(ids_ref.valid());

  caors::meta::set_view set = ids_ref.get_capability<caors::meta::set_capability>();
  CHECK(set.valid());
  CHECK(set.writable());
  CHECK(set.insert_value(caors::any::from(3)));
  CHECK(ids.contains(3));

  caors::hash_map<int, int> values{};
  caors::any_ref ref = caors::any_ref::from(values);
  REQUIRE(ref.valid());

  caors::meta::associative_view map = ref.get_capability<caors::meta::associative_capability>();
  CHECK(map.valid());
  CHECK(map.writable());
  CHECK(map.insert_value(caors::any::from(3), caors::any::from(30)));
  CHECK(values.at(3) == 30);

  const caors::any_ref readonly_ref = caors::any_ref::from_const(values);
  caors::meta::associative_view readonly_map =
      readonly_ref.get_capability<caors::meta::associative_capability>();
  CHECK(readonly_map.valid());
  CHECK_FALSE(readonly_map.writable());
  CHECK_FALSE(readonly_map.insert_value(caors::any::from(4), caors::any::from(40)));

  caors::any copied = caors::any::from(values);
  caors::meta::associative_view copied_map =
      copied.get_capability<caors::meta::associative_capability>();
  CHECK(copied_map.valid());
  CHECK(copied_map.writable());
  CHECK(copied_map.insert_value(caors::any::from(5), caors::any::from(50)));

  const std::optional<std::size_t> copied_size = copied_map.size();
  REQUIRE(copied_size.has_value());
  CHECK(*copied_size == 2);
}
