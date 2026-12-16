// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：meta_associative_associative_view_exposes_key_and_value_metadata_test.cpp

#include "caors/meta/cap/associative.h"
#include "caors/meta/cap/set.h"
#include "caors/meta/registry_builder.h"
#include <memory>
#include <ranges>

#include "meta_property_test_support.h"

using namespace test_meta;

TEST_CASE("meta - associative property view exposes key and value metadata", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  REQUIRE(test_registry_builder.type<hash_map_holder>("caors.test.meta.hash_map_holder")
              .property<&hash_map_holder::values>("values")
              .commit()
              .ok());

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  auto reflected = test_registry.find_type("caors.test.meta.hash_map_holder");
  REQUIRE(reflected);

  auto values = reflected.find_property("values");
  REQUIRE(values);
  CHECK(values.get_type().capability<caors::meta::cap::associative>());
  CHECK(values.get_type().name() == "caors.unordered_map<i32,i32>");
  CHECK(values.get_type().capability<caors::meta::cap::associative>().key_type().id() ==
        registered_type_id(test_registry, "i32"));
  CHECK(values.get_type().capability<caors::meta::cap::associative>().key_type().name() == "i32");
  CHECK(values.get_type().capability<caors::meta::cap::associative>().mapped_type().id() ==
        registered_type_id(test_registry, "i32"));
  CHECK(values.get_type().capability<caors::meta::cap::associative>().mapped_type().name() ==
        "i32");
}

// 原测试文件：meta_associative_associative_view_supports_dynamic_operations_test.cpp

#include "meta_property_test_support.h"

using namespace test_meta;

TEST_CASE("meta - associative property view supports dynamic operations", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  REQUIRE(test_registry_builder.type<hash_map_ops_holder>("caors.test.meta.hash_map_ops_holder")
              .property<&hash_map_ops_holder::values>("values")
              .commit()
              .ok());

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  auto reflected = test_registry.find_type("caors.test.meta.hash_map_ops_holder");
  REQUIRE(reflected);

  auto values = reflected.find_property("values");
  REQUIRE(values);

  hash_map_ops_holder instance{};
  namespace cap = caors::meta::cap;
  auto host = values.get_ref(caors::meta::make_any_ref(reflected, instance));
  auto facade = host.get_type().capability<cap::associative>();
  REQUIRE(facade);
  CHECK(facade.key_type().id() == registered_type_id(test_registry, "i32"));
  CHECK(facade.mapped_type().name() == "i32");
  auto map = facade.bind<cap::access::read_write>(host);
  REQUIRE(map);
  int k = 7;
  auto key = caors::meta::make_any_ref(facade.key_type(), k);
  REQUIRE(map->insert(key, copy_integer(facade.mapped_type(), 70)));
  CHECK_FALSE(map->insert(key, copy_integer(facade.mapped_type(), 700)));
  float wrong_key = 8.0F;
  CHECK_FALSE(
      map->insert(caors::meta::make_any_ref(caors::meta::resolve<float>(test_registry), wrong_key),
                  copy_integer(facade.mapped_type(), 80)));
  CHECK(map->size() == 1);
  const auto readonly =
      values.get_ref(caors::meta::make_any_ref(reflected, std::as_const(instance)));
  CHECK_FALSE(readonly.writable());
  auto read = readonly.capability<cap::associative>();
  REQUIRE(read);
  std::size_t count = 0;
  CHECK(read->visit([&](caors::const_any_ref entry_key, caors::const_any_ref mapped) {
    REQUIRE(entry_key.try_cast<const int>());
    REQUIRE(mapped.try_cast<const int>());
    CHECK(*entry_key.try_cast<const int>() == k);
    CHECK(*mapped.try_cast<const int>() == 70);
    CHECK_FALSE(entry_key.writable());
    CHECK_FALSE(mapped.writable());
    ++count;
    return true;
  }));
  CHECK(count == 1);
  REQUIRE(map->erase(key));
  CHECK(instance.values.empty());
}

// 原测试文件：meta_associative_set_view_exposes_element_metadata_test.cpp

#include "meta_property_test_support.h"

using namespace test_meta;

TEST_CASE("meta - set property view exposes element metadata", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  REQUIRE(test_registry_builder.type<hash_set_holder>("caors.test.meta.hash_set_holder")
              .property<&hash_set_holder::values>("values")
              .commit()
              .ok());

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  auto reflected = test_registry.find_type("caors.test.meta.hash_set_holder");
  REQUIRE(reflected);

  auto values = reflected.find_property("values");
  REQUIRE(values);
  CHECK(values.get_type().capability<caors::meta::cap::set>());
  CHECK(values.get_type().name() == "caors.unordered_set<i32>");
  CHECK(values.get_type().capability<caors::meta::cap::set>().key_type().id() ==
        registered_type_id(test_registry, "i32"));
  CHECK(values.get_type().capability<caors::meta::cap::set>().key_type().name() == "i32");

  hash_set_holder instance{};
  namespace cap = caors::meta::cap;
  auto host = values.get_ref(caors::meta::make_any_ref(reflected, instance));
  auto facade = host.get_type().capability<cap::set>();
  REQUIRE(facade);
  CHECK(facade.key_type().name() == "i32");
  auto set = facade.bind<cap::access::read_write>(host);
  REQUIRE(set);
  int k = 11;
  auto key = caors::meta::make_any_ref(facade.key_type(), k);
  REQUIRE(set->insert(key));
  CHECK_FALSE(set->insert(key));
  float wrong_key = 2.0F;
  CHECK_FALSE(set->insert(
      caors::meta::make_any_ref(caors::meta::resolve<float>(test_registry), wrong_key)));
  CHECK(set->size() == 1);
  auto readonly = values.get_ref(caors::meta::make_any_ref(reflected, std::as_const(instance)));
  CHECK_FALSE(readonly.writable());
  REQUIRE(set->as_const().visit([&](caors::const_any_ref element) {
    REQUIRE(element.try_cast<const int>());
    CHECK(*element.try_cast<const int>() == k);
    CHECK_FALSE(element.writable());
    return true;
  }));
  REQUIRE(set->erase(key));
  CHECK(instance.values.empty());
}

TEST_CASE("Map 和 Set 迭代器复制后独立前进并只读借用原生元素", "[meta][capability]") {
  namespace cap = caors::meta::cap;
  std::map<int, std::unique_ptr<int>> values;
  values.emplace(2, std::make_unique<int>(3));
  values.emplace(9, std::make_unique<int>(10));
  auto host = caors::meta::make_any_ref(values);
  auto map = host.capability<cap::associative, cap::access::read_write>().value();
  REQUIRE(map.iterable());
  static_assert(std::ranges::forward_range<decltype(map)>);
  auto first = host.capability<cap::associative>().value().begin();
  auto it = first;
  auto previous = it++;
  CHECK(previous == first);
  CHECK(first != it);
  auto [key, mapped] = *first;
  CHECK(key.data() == &values.begin()->first);
  CHECK(mapped.data() == &values.begin()->second);
  CHECK_FALSE(key.writable());
  CHECK_FALSE(mapped.writable());
  CHECK((*it).second.data() == &values.at(9));
  CHECK(++it == map.end());
  std::size_t visited = 0;
  for (auto [k, v] : map) {
    CHECK(k.valid());
    CHECK(v.valid());
    ++visited;
  }
  CHECK(visited == values.size());

  std::set<int> keys;
  auto set = caors::meta::make_any_ref(keys).capability<cap::set>().value();
  REQUIRE(set.iterable());
  static_assert(std::ranges::forward_range<decltype(set)>);
  CHECK(set.begin() == set.end());
  keys.insert(4);
  for (auto entry : set) {
    CHECK_FALSE(entry.writable());
    CHECK(entry.data() == &*keys.begin());
  }
}

TEST_CASE("映射位置拥有键副本并按宿主等价关系重新定位", "[meta][capability]") {
  namespace cap = caors::meta::cap;
  auto less = [width = 10](int a, int b) { return a / width < b / width; };
  using map_type = std::map<int, int, decltype(less)>;
  map_type map(less);
  auto registry = caors::meta::registry_builder{}.build().value();
  const auto native = registry.resolve<map_type>();
  const auto integer = registry.resolve<int>();
  auto facade = native.capability<cap::associative>();
  REQUIRE(facade);
  CHECK(integer.same_context_type(facade.mapped_type()));
  auto view = facade.bind<cap::access::read_write>(caors::meta::make_any_ref(native, map));
  REQUIRE(view);
  int k = 12, v = 47;
  auto key = caors::meta::make_any_ref(integer, k);
  auto location = view->find(key);
  CHECK_FALSE(location.available());
  auto candidate = caors::meta::any::copy_from_raw(integer, &v);
  REQUIRE(view->insert(key, std::move(candidate)));
  CHECK_FALSE(candidate);
  k = 19;
  candidate = caors::meta::any::copy_from_raw(integer, &v);
  CHECK_FALSE(view->insert(key, std::move(candidate)));
  CHECK(candidate);
  k = 52;
  CHECK(location.try_borrow().data() == &map.at(11));
  map.clear();
  CHECK_FALSE(location.available());
  map.emplace(18, 93);
  CHECK(location.try_borrow().data() == &map.at(12));
  std::size_t count = 0;
  CHECK(view->visit([&](auto observed_key, auto observed_value) {
    ++count;
    CHECK_FALSE(observed_key.writable());
    CHECK_FALSE(observed_value.writable());
    return true;
  }));
  CHECK(count == 1);
  auto other = caors::meta::registry_builder{}.build().value();
  auto foreign_key = caors::meta::make_any_ref(other.resolve<int>(), k);
  CHECK_FALSE(view->find(foreign_key).valid());
}

TEST_CASE("集合复制键并通过只读引用访问", "[meta][capability]") {
  namespace cap = caors::meta::cap;
  std::set<int> set;
  auto view = caors::meta::make_any_ref(set).capability<cap::set, cap::access::read_write>();
  REQUIRE(view);
  int k = 4;
  auto key = caors::meta::make_any_ref(k);
  REQUIRE(view->insert(key));
  CHECK_FALSE(view->insert(key));
  auto readonly = view->as_const();
  CHECK(readonly.contains(key));
  CHECK_FALSE(readonly.visit([](auto value) {
    CHECK_FALSE(value.writable());
    return false;
  }));
  REQUIRE(view->erase(key));
  CHECK_FALSE(view->erase(key));
  CHECK(readonly.size() == 0);
}
