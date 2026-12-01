// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：meta_sequence_custom_sequence_traits_expose_sequence_view_test.cpp

#include "caors/meta/cap/sequence/model.h"
#include "caors/meta/cap/sequence_identity.h"
#include "caors/meta/registry_builder.h"
#include "meta_property_test_support.h"

#include "caors/meta/value/associative_entry_ref.h"
#include "caors/meta/value/capabilities.h"

using namespace test_meta;

namespace {

struct move_only_sequence : custom_sequence<int> {
  move_only_sequence() = default;
  move_only_sequence(move_only_sequence&&) = default;
};

} // namespace

namespace caors::meta::cap {

template <>
struct sequence_traits<move_only_sequence> : sequence_traits<test_meta::custom_sequence<int>> {
  using value_type = move_only_sequence;
  static constexpr std::string_view type_name_prefix() noexcept {
    return "test.move_only_sequence";
  }
};

} // namespace caors::meta::cap

TEST_CASE("不可复制的序列仍可通过反射访问元素", "[meta]") {
  move_only_sequence source;
  source.values.push_back(17);
  const auto type = caors::meta::resolve<move_only_sequence>();
  REQUIRE(type.kind() == caors::meta::type_kind::sequence);
  CHECK_FALSE(caors::any::copy_from_raw(type, &source));
  auto view = caors::meta::any_ref::from(source).get_capability<caors::meta::sequence_capability>();
  REQUIRE(view);
  CHECK(view.size() == 1);
  const auto element = view.element_ref(0);
  REQUIRE(element.try_get<int>() != nullptr);
  CHECK(*element.try_get<int>() == 17);
}

TEST_CASE("meta - small vector exposes capacity-aware sequence identity", "[meta]") {
  using small_type = caors::small_vector<int, 4>;
  const caors::meta::type type = caors::meta::resolve<small_type>();

  CHECK(type.kind() == caors::meta::type_kind::sequence);
  CHECK(type.name() == "caors.small_vector<int,4>");
  CHECK(type.id() != caors::meta::resolve<caors::small_vector<int, 8>>().id());

  small_type values{1, 2};
  caors::meta::sequence_view view =
      caors::meta::any_ref::from(values).get_capability<caors::meta::sequence_capability>();
  REQUIRE(view);
  CHECK(view.append_value(caors::any::from(3)));
  REQUIRE(view.size().has_value());
  CHECK(*view.size() == 3);
  CHECK(values.back() == 3);
}

TEST_CASE("meta - custom sequence traits expose property view", "[meta]") {
  REQUIRE(
      caors::registration::type_<custom_sequence_holder>("caors.test.meta.custom_sequence_holder")
          .meta()
          .property("values", &custom_sequence_holder::values)
          .commit()
          .succeeded());

  auto reflected = caors::meta::find("caors.test.meta.custom_sequence_holder");
  REQUIRE(reflected);

  auto values = reflected.find_property("values");
  REQUIRE(values);
  CHECK(values.kind() == caors::meta::type_kind::sequence);
  CHECK(values.get_type().name() == "test.custom_sequence<int>");
  CHECK(values.get_element_type().id() == registered_type_id("int"));
  CHECK(values.get_element_type().name() == "int");

  custom_sequence_holder instance{};
  caors::meta::sequence_view sequence = values.get_ref(caors::meta::view(instance))
                                            .get_capability<caors::meta::sequence_capability>();
  CHECK(sequence.append_value(caors::any::from(21)));
  CHECK(sequence.append_value(caors::any::from(34)));

  const std::optional<std::size_t> size = sequence.size();
  REQUIRE(size.has_value());
  CHECK(*size == 2);

  caors::any_ref first = sequence.element_ref(0);
  REQUIRE(first.valid());
  const int* first_value = first.try_get<int>();
  REQUIRE(first_value != nullptr);
  CHECK(*first_value == 21);

  CHECK(sequence.resize(1));
  CHECK(instance.values.values.size() == 1);
  CHECK(sequence.clear());
  CHECK(instance.values.values.empty());
}

// 原测试文件：meta_sequence_fixed_std_span_field_name_includes_extent_test.cpp

#include "meta_property_test_support.h"

#include "caors/meta/value/associative_entry_ref.h"
#include "caors/meta/value/capabilities.h"

using namespace test_meta;

TEST_CASE("meta - fixed std span field name includes extent", "[meta]") {
  REQUIRE(caors::registration::type_<fixed_span_holder>("caors.test.meta.fixed_span_holder")
              .meta()
              .property("values", &fixed_span_holder::values)
              .commit()
              .succeeded());

  auto reflected = caors::meta::find("caors.test.meta.fixed_span_holder");
  REQUIRE(reflected);

  auto values = reflected.find_property("values");
  REQUIRE(values);
  CHECK(values.kind() == caors::meta::type_kind::sequence);
  CHECK(values.get_type().name() == "std.span<int,3>");
  CHECK(values.get_element_type().id() == registered_type_id("int"));
}

// 原测试文件：meta_sequence_list_view_uses_sequence_traits_test.cpp

#include "meta_property_test_support.h"

#include "caors/meta/value/associative_entry_ref.h"
#include "caors/meta/value/capabilities.h"

using namespace test_meta;

TEST_CASE("meta - list property view uses sequence traits", "[meta]") {
  REQUIRE(caors::registration::type_<list_holder>("caors.test.meta.list_holder")
              .meta()
              .property("values", &list_holder::values)
              .commit()
              .succeeded());

  auto reflected = caors::meta::find("caors.test.meta.list_holder");
  REQUIRE(reflected);

  auto values = reflected.find_property("values");
  REQUIRE(values);
  CHECK(values.kind() == caors::meta::type_kind::sequence);
  CHECK(values.get_type().name() == "caors.list<int>");
  CHECK(values.get_element_type().id() == registered_type_id("int"));

  list_holder instance{};
  instance.values.push_back(3);
  instance.values.push_back(5);

  caors::meta::sequence_view sequence = values.get_ref(caors::meta::view(instance))
                                            .get_capability<caors::meta::sequence_capability>();
  CHECK(sequence.valid());
  CHECK(sequence.writable());

  caors::any_ref second = sequence.element_ref(1);
  REQUIRE(second.valid());
  CHECK(second.try_set(8));

  auto iterator = instance.values.begin();
  std::advance(iterator, 1);
  CHECK(*iterator == 8);

  CHECK(sequence.append_value(caors::any::from(13)));
  CHECK(instance.values.back() == 13);
}

// 原测试文件：meta_sequence_sequence_view_exposes_element_metadata_test.cpp

#include "meta_property_test_support.h"

#include "caors/meta/value/associative_entry_ref.h"
#include "caors/meta/value/capabilities.h"

using namespace test_meta;

TEST_CASE("meta - sequence property view exposes element metadata", "[meta]") {
  REQUIRE(caors::registration::type_<vector_holder>("caors.test.meta.vector_holder")
              .meta()
              .property("values", &vector_holder::values)
              .commit()
              .succeeded());

  auto reflected = caors::meta::find("caors.test.meta.vector_holder");
  REQUIRE(reflected);

  auto values = reflected.find_property("values");
  REQUIRE(values);
  CHECK(values.kind() == caors::meta::type_kind::sequence);
  CHECK(values.is_sequence());
  CHECK(values.get_value_type().id() == registered_type_id("int"));
  CHECK(values.get_element_type().id() == registered_type_id("int"));
  CHECK(values.get_element_type().name() == "int");

  vector_holder instance{};
  instance.values.push_back(3);
  instance.values.push_back(5);

  caors::meta::sequence_view sequence = values.get_ref(caors::meta::view(instance))
                                            .get_capability<caors::meta::sequence_capability>();
  CHECK(sequence.valid());
  CHECK(sequence.writable());
  CHECK(sequence.get_value_type().id() == registered_type_id("int"));
  CHECK(sequence.get_value_type().name() == "int");
  CHECK(sequence.get_element_type().id() == registered_type_id("int"));
  CHECK(sequence.get_element_type().name() == "int");

  int sequence_sum = 0;
  for (caors::any_ref value : sequence) {
    const int* typed = value.try_get<int>();
    REQUIRE(typed != nullptr);
    sequence_sum += *typed;
  }
  CHECK(sequence_sum == 8);

  const std::optional<std::size_t> size = sequence.size();
  REQUIRE(size.has_value());
  CHECK(*size == 2);

  const vector_holder& readonly_instance = instance;
  caors::meta::sequence_view readonly_sequence =
      values.get_ref(caors::meta::view_const(readonly_instance))
          .get_capability<caors::meta::sequence_capability>();
  CHECK(readonly_sequence.valid());
  CHECK_FALSE(readonly_sequence.writable());

  caors::any_ref first = readonly_sequence.element_ref(0);
  REQUIRE(first.valid());
  CHECK_FALSE(first.writable());
  const int* first_value = first.try_get<int>();
  REQUIRE(first_value != nullptr);
  CHECK(*first_value == 3);

  caors::any_ref second = sequence.element_ref(1);
  REQUIRE(second.valid());
  CHECK(second.writable());
  CHECK(second.try_set<int>(8));
  CHECK(instance.values[1] == 8);

  CHECK(sequence.append_value(caors::any::from(13)));
  REQUIRE(instance.values.size() == 3);
  CHECK(instance.values[2] == 13);

  CHECK(sequence.resize(4));
  REQUIRE(instance.values.size() == 4);
  CHECK(instance.values[3] == 0);

  CHECK(sequence.clear());
  CHECK(instance.values.empty());
}

// 原测试文件：meta_sequence_std_array_view_uses_fixed_sequence_traits_test.cpp

#include "meta_property_test_support.h"

#include "caors/meta/value/associative_entry_ref.h"
#include "caors/meta/value/capabilities.h"

using namespace test_meta;

TEST_CASE("meta - std array property view uses fixed sequence traits", "[meta]") {
  REQUIRE(caors::registration::type_<array_holder>("caors.test.meta.array_holder")
              .meta()
              .property("values", &array_holder::values)
              .commit()
              .succeeded());

  auto reflected = caors::meta::find("caors.test.meta.array_holder");
  REQUIRE(reflected);

  auto values = reflected.find_property("values");
  REQUIRE(values);
  CHECK(values.kind() == caors::meta::type_kind::sequence);
  CHECK(values.get_type().name() == "std.array<int,3>");
  CHECK(values.get_element_type().id() == registered_type_id("int"));

  array_holder instance{{1, 2, 3}};
  caors::meta::sequence_view sequence = values.get_ref(caors::meta::view(instance))
                                            .get_capability<caors::meta::sequence_capability>();
  REQUIRE(sequence.valid());
  CHECK(sequence.writable());

  const std::optional<std::size_t> size = sequence.size();
  REQUIRE(size.has_value());
  CHECK(*size == 3);

  caors::any_ref second = sequence.element_ref(1);
  REQUIRE(second.valid());
  CHECK(second.try_set(8));
  CHECK(instance.values[1] == 8);

  CHECK(sequence.resize(3));
  CHECK_FALSE(sequence.resize(2));
  CHECK_FALSE(sequence.append_value(caors::any::from(13)));
}

// 原测试文件：meta_sequence_std_span_view_is_borrowed_sequence_test.cpp

#include "meta_property_test_support.h"

#include "caors/meta/value/associative_entry_ref.h"
#include "caors/meta/value/capabilities.h"

using namespace test_meta;

TEST_CASE("meta - std span property view is borrowed sequence", "[meta]") {
  REQUIRE(caors::registration::type_<span_holder>("caors.test.meta.span_holder")
              .meta()
              .property("values", &span_holder::values)
              .commit()
              .succeeded());

  auto reflected = caors::meta::find("caors.test.meta.span_holder");
  REQUIRE(reflected);

  auto values = reflected.find_property("values");
  REQUIRE(values);
  CHECK(values.kind() == caors::meta::type_kind::sequence);
  CHECK(values.get_type().name() == "std.span<int>");
  CHECK(values.get_element_type().id() == registered_type_id("int"));

  std::array<int, 3> storage{1, 2, 3};
  span_holder instance{std::span<int>{storage}};
  caors::meta::sequence_view sequence = values.get_ref(caors::meta::view(instance))
                                            .get_capability<caors::meta::sequence_capability>();
  REQUIRE(sequence.valid());
  CHECK(sequence.writable());

  const std::optional<std::size_t> size = sequence.size();
  REQUIRE(size.has_value());
  CHECK(*size == 3);

  caors::any_ref second = sequence.element_ref(1);
  REQUIRE(second.valid());
  CHECK(second.try_set(8));
  CHECK(storage[1] == 8);

  CHECK(sequence.resize(3));
  CHECK_FALSE(sequence.resize(2));
  CHECK_FALSE(sequence.append_value(caors::any::from(13)));
}

TEST_CASE("序列的注册绑定贯穿 Facade、View 和元素位置", "[meta][capability]") {
  namespace cap = caors::meta::cap;
  using native = std::vector<int>;
  auto binding = cap::capability_model<cap::sequence, cap::sequence_traits<native>>::make();
  binding.ops.fixed_size = 1;
  binding.ops.size = [](const void*) noexcept -> std::size_t { return 1; };
  binding.ops.element = [](const void* p, std::size_t i) noexcept -> const void* {
    const auto& values = *static_cast<const native*>(p);
    return i == 0 && !values.empty() ? &values.back() : nullptr;
  };
  binding.ops.mutable_element = nullptr;
  constexpr auto id = caors::guid::literal("65993271-36be-4bcf-991d-6078c3aca623");
  caors::meta::registry_builder builder;
  REQUIRE_FALSE(builder.type<native>(id).capability<cap::sequence>(binding).commit());
  auto registry = builder.build().value();
  auto type = registry.resolve<native>();
  native values{11, 22};
  auto host = caors::meta::any_ref::from(type, &values);
  auto facade = type.capability<cap::sequence>();
  REQUIRE(facade);
  CHECK(facade.fixed_extent() == 1);
  CHECK(registry.owns(facade.element_type()));
  auto view = facade.bind<cap::access::read_write>(host);
  REQUIRE(view);
  CHECK(view->size() == 1);
  auto location = view->at(0);
  CHECK(location.try_borrow_const().data() == &values.back());
  CHECK_FALSE(location.borrowable());
  CHECK(view->as_const().at(0).try_borrow_const().data() == &values.back());
  CHECK_FALSE(facade.bind<cap::access::read_write>(
      caors::meta::any_ref::from(type, &std::as_const(values))));
  auto other = caors::meta::registry_builder{}.build().value();
  CHECK_FALSE(facade.bind(caors::meta::any_ref::from(other.resolve<native>(), &values)));
  CHECK_FALSE(type.capability<cap::sequence_identity>());
}

TEST_CASE("身份定位随 GUID 移动并在同一身份重插后恢复", "[meta][capability]") {
  namespace cap = caors::meta::cap;
  using native = caors::core::identified_sequence<int>;
  constexpr auto a = caors::guid::literal("d2322a40-16fe-4010-9037-f5f9b759e403");
  constexpr auto b = caors::guid::literal("5c73dfeb-22d3-43d0-9a5f-b20c7714595b");
  native values;
  REQUIRE(values.emplace(0, a, 10));
  REQUIRE(values.emplace(1, b, 20));
  auto host = caors::meta::any_ref::from(values);
  auto identity = host.capability<cap::sequence_identity>();
  REQUIRE(identity);
  auto location = identity->find(a);
  REQUIRE(values.move(a, 1));
  CHECK(identity->find_index(a) == 1);
  CHECK(location.try_borrow_const().data() == values.find(a));
  REQUIRE(values.erase(a));
  CHECK_FALSE(location.available());
  REQUIRE(values.emplace(0, a, 30));
  CHECK(location.try_borrow_const().data() == values.find(a));
}
