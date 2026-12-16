// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：meta_sequence_custom_sequence_traits_expose_sequence_view_test.cpp

#include "../../failing_resource.h"
#include "caors/containers/small_vector.h"
#include "caors/meta/cap/sequence.h"
#include "caors/meta/cap/sequence/model.h"
#include "caors/meta/cap/sequence_identity.h"
#include "caors/meta/registry_builder.h"
#include "meta_property_test_support.h"
#include <algorithm>
#include <array>
#include <deque>
#include <forward_list>
#include <list>

using namespace test_meta;

namespace {

struct read_only_sequence_traits {
  static constexpr bool enabled = true;
  using value_type = std::array<int, 1>;
  using element_type = int;

  static std::size_t size(const value_type& values) noexcept { return values.size(); }
  static const int* element(const value_type& values, std::size_t i) noexcept { return &values[i]; }
};

TEST_CASE("只读序列重载不会为可写宿主生成写入入口", "[meta]") {
  namespace cap = caors::meta::cap;
  const auto ops = cap::model<cap::sequence, read_only_sequence_traits>::make_ops();
  read_only_sequence_traits::value_type values{42};
  CHECK(ops.element(&values, 0) == values.data());
  CHECK(ops.mutable_element == nullptr);
}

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
  REQUIRE(type.capability<caors::meta::cap::sequence>());
  CHECK_FALSE(caors::any::copy_from_raw(type, &source));
  auto view = caors::meta::make_any_ref(source)
                  .capability<caors::meta::cap::sequence, caors::meta::cap::access::read_write>()
                  .value();
  REQUIRE(view);
  CHECK(view.size() == 1);
  const auto element = view.at(0).try_borrow();
  REQUIRE(element.try_cast<const int>() != nullptr);
  CHECK(*element.try_cast<const int>() == 17);
}

TEST_CASE("meta - small vector exposes capacity-aware sequence identity", "[meta]") {
  using small_type = caors::small_vector<int, 4>;
  const caors::meta::type type = caors::meta::resolve<small_type>();

  CHECK(type.capability<caors::meta::cap::sequence>());
  CHECK(type.name() == "caors.small_vector<i32,4>");
  CHECK(type.id() != caors::meta::resolve<caors::small_vector<int, 8>>().id());

  small_type values{1, 2};
  auto view = caors::meta::make_any_ref(values)
                  .capability<caors::meta::cap::sequence, caors::meta::cap::access::read_write>()
                  .value();
  REQUIRE(view);
  CHECK(view.insert(view.size(), caors::meta::make_any<int>(3)));
  CHECK(view.size() == 3);
  CHECK(values.back() == 3);
}

TEST_CASE("meta - custom sequence traits expose property view", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  REQUIRE(
      test_registry_builder.type<custom_sequence_holder>("caors.test.meta.custom_sequence_holder")
          .property<&custom_sequence_holder::values>("values")
          .commit()
          .ok());

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  auto reflected = test_registry.find_type("caors.test.meta.custom_sequence_holder");
  REQUIRE(reflected);

  auto values = reflected.find_property("values");
  REQUIRE(values);
  CHECK(values.get_type().capability<caors::meta::cap::sequence>());
  CHECK(values.get_type().name() == "test.custom_sequence<i32>");
  CHECK(values.get_type().capability<caors::meta::cap::sequence>().element_type().id() ==
        registered_type_id(test_registry, "i32"));
  CHECK(values.get_type().capability<caors::meta::cap::sequence>().element_type().name() == "i32");

  custom_sequence_holder instance{};
  auto sequence =
      values.get_ref(caors::meta::make_any_ref(reflected, instance))
          .capability<caors::meta::cap::sequence, caors::meta::cap::access::read_write>()
          .value();
  CHECK(sequence.insert(
      sequence.size(),
      copy_integer(values.get_type().capability<caors::meta::cap::sequence>().element_type(), 21)));
  CHECK(sequence.insert(
      sequence.size(),
      copy_integer(values.get_type().capability<caors::meta::cap::sequence>().element_type(), 34)));

  CHECK(sequence.size() == 2);

  caors::any_ref first = sequence.at(0).try_borrow();
  REQUIRE(first.valid());
  const int* first_value = first.try_cast<const int>();
  REQUIRE(first_value != nullptr);
  CHECK(*first_value == 21);

  CHECK(sequence.erase(1));
  CHECK(instance.values.values.size() == 1);
  while (sequence.size())
    REQUIRE(sequence.erase(sequence.size() - 1));
  CHECK(instance.values.values.empty());
}

// 原测试文件：meta_sequence_fixed_std_span_field_name_includes_extent_test.cpp

#include "meta_property_test_support.h"

using namespace test_meta;

TEST_CASE("meta - fixed std span field name includes extent", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  REQUIRE(test_registry_builder.type<fixed_span_holder>("caors.test.meta.fixed_span_holder")
              .property<&fixed_span_holder::values>("values")
              .commit()
              .ok());

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  auto reflected = test_registry.find_type("caors.test.meta.fixed_span_holder");
  REQUIRE(reflected);

  auto values = reflected.find_property("values");
  REQUIRE(values);
  CHECK(values.get_type().capability<caors::meta::cap::sequence>());
  CHECK(values.get_type().name() == "std.span<i32,3>");
  CHECK(values.get_type().capability<caors::meta::cap::sequence>().element_type().id() ==
        registered_type_id(test_registry, "i32"));
}

// 原测试文件：meta_sequence_list_view_uses_sequence_traits_test.cpp

#include "meta_property_test_support.h"

using namespace test_meta;

TEST_CASE("meta - list property view uses sequence traits", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  REQUIRE(test_registry_builder.type<list_holder>("caors.test.meta.list_holder")
              .property<&list_holder::values>("values")
              .commit()
              .ok());

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  auto reflected = test_registry.find_type("caors.test.meta.list_holder");
  REQUIRE(reflected);

  auto values = reflected.find_property("values");
  REQUIRE(values);
  CHECK(values.get_type().capability<caors::meta::cap::sequence>());
  CHECK(values.get_type().name() == "caors.list<i32>");
  CHECK(values.get_type().capability<caors::meta::cap::sequence>().element_type().id() ==
        registered_type_id(test_registry, "i32"));

  list_holder instance{};
  instance.values.push_back(3);
  instance.values.push_back(5);

  auto sequence =
      values.get_ref(caors::meta::make_any_ref(reflected, instance))
          .capability<caors::meta::cap::sequence, caors::meta::cap::access::read_write>()
          .value();
  CHECK(sequence.valid());
  CHECK(sequence.writable());

  caors::any_ref second = sequence.at(1).try_borrow();
  REQUIRE(second.valid());
  CHECK(second.try_set(8));

  auto iterator = instance.values.begin();
  std::advance(iterator, 1);
  CHECK(*iterator == 8);

  CHECK(sequence.insert(
      sequence.size(),
      copy_integer(values.get_type().capability<caors::meta::cap::sequence>().element_type(), 13)));
  CHECK(instance.values.back() == 13);
}

// 原测试文件：meta_sequence_sequence_view_exposes_element_metadata_test.cpp

#include "meta_property_test_support.h"

using namespace test_meta;

TEST_CASE("meta - sequence property view exposes element metadata", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  REQUIRE(test_registry_builder.type<vector_holder>("caors.test.meta.vector_holder")
              .property<&vector_holder::values>("values")
              .commit()
              .ok());

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  auto reflected = test_registry.find_type("caors.test.meta.vector_holder");
  REQUIRE(reflected);

  auto values = reflected.find_property("values");
  REQUIRE(values);
  CHECK(values.get_type().capability<caors::meta::cap::sequence>());
  CHECK(values.get_type().capability<caors::meta::cap::sequence>().element_type().id() ==
        registered_type_id(test_registry, "i32"));
  CHECK(values.get_type().capability<caors::meta::cap::sequence>().element_type().name() == "i32");

  vector_holder instance{};
  instance.values.push_back(3);
  instance.values.push_back(5);

  auto sequence =
      values.get_ref(caors::meta::make_any_ref(reflected, instance))
          .capability<caors::meta::cap::sequence, caors::meta::cap::access::read_write>()
          .value();
  CHECK(sequence.valid());
  CHECK(sequence.writable());
  const auto element_type =
      sequence.get_type().capability<caors::meta::cap::sequence>().element_type();
  CHECK(element_type.id() == registered_type_id(test_registry, "i32"));
  CHECK(element_type.name() == "i32");

  int sequence_sum = 0;
  for (std::size_t i = 0; i < sequence.size(); ++i) {
    auto value = sequence.at(i).try_borrow_const();
    const int* typed = value.try_cast<const int>();
    REQUIRE(typed != nullptr);
    sequence_sum += *typed;
  }
  CHECK(sequence_sum == 8);

  CHECK(sequence.size() == 2);

  const vector_holder& readonly_instance = instance;
  auto readonly_sequence =
      values.get_ref(caors::meta::make_any_ref(reflected, std::as_const(readonly_instance)))
          .capability<caors::meta::cap::sequence>()
          .value();
  CHECK(readonly_sequence.valid());
  CHECK_FALSE(readonly_sequence.writable());

  auto first = readonly_sequence.at(0).try_borrow_const();
  REQUIRE(first.valid());
  CHECK_FALSE(first.writable());
  const int* first_value = first.try_cast<const int>();
  REQUIRE(first_value != nullptr);
  CHECK(*first_value == 3);

  caors::any_ref second = sequence.at(1).try_borrow();
  REQUIRE(second.valid());
  CHECK(second.writable());
  CHECK(second.try_set<int>(8));
  CHECK(instance.values[1] == 8);

  CHECK(sequence.insert(
      sequence.size(),
      copy_integer(values.get_type().capability<caors::meta::cap::sequence>().element_type(), 13)));
  REQUIRE(instance.values.size() == 3);
  CHECK(instance.values[2] == 13);

  CHECK(sequence.insert(
      sequence.size(),
      copy_integer(values.get_type().capability<caors::meta::cap::sequence>().element_type(), 0)));
  REQUIRE(instance.values.size() == 4);
  CHECK(instance.values[3] == 0);

  while (sequence.size())
    REQUIRE(sequence.erase(sequence.size() - 1));
  CHECK(instance.values.empty());
}

// 原测试文件：meta_sequence_std_array_view_uses_fixed_sequence_traits_test.cpp

#include "meta_property_test_support.h"

using namespace test_meta;

TEST_CASE("meta - std array property view uses fixed sequence traits", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  REQUIRE(test_registry_builder.type<array_holder>("caors.test.meta.array_holder")
              .property<&array_holder::values>("values")
              .commit()
              .ok());

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  auto reflected = test_registry.find_type("caors.test.meta.array_holder");
  REQUIRE(reflected);

  auto values = reflected.find_property("values");
  REQUIRE(values);
  CHECK(values.get_type().capability<caors::meta::cap::sequence>());
  CHECK(values.get_type().name() == "std.array<i32,3>");
  CHECK(values.get_type().capability<caors::meta::cap::sequence>().element_type().id() ==
        registered_type_id(test_registry, "i32"));

  array_holder instance{{1, 2, 3}};
  auto sequence =
      values.get_ref(caors::meta::make_any_ref(reflected, instance))
          .capability<caors::meta::cap::sequence, caors::meta::cap::access::read_write>()
          .value();
  REQUIRE(sequence.valid());
  CHECK(sequence.writable());

  CHECK(sequence.size() == 3);

  caors::any_ref second = sequence.at(1).try_borrow();
  REQUIRE(second.valid());
  CHECK(second.try_set(8));
  CHECK(instance.values[1] == 8);

  CHECK_FALSE(sequence.erase(2));
  CHECK_FALSE(sequence.insert(
      sequence.size(),
      copy_integer(values.get_type().capability<caors::meta::cap::sequence>().element_type(), 13)));
}

// 原测试文件：meta_sequence_std_span_view_is_borrowed_sequence_test.cpp

#include "meta_property_test_support.h"

using namespace test_meta;

TEST_CASE("meta - std span property view is borrowed sequence", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  REQUIRE(test_registry_builder.type<span_holder>("caors.test.meta.span_holder")
              .property<&span_holder::values>("values")
              .commit()
              .ok());

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  auto reflected = test_registry.find_type("caors.test.meta.span_holder");
  REQUIRE(reflected);

  auto values = reflected.find_property("values");
  REQUIRE(values);
  CHECK(values.get_type().capability<caors::meta::cap::sequence>());
  CHECK(values.get_type().name() == "std.span<i32>");
  CHECK(values.get_type().capability<caors::meta::cap::sequence>().element_type().id() ==
        registered_type_id(test_registry, "i32"));

  std::array<int, 3> storage{1, 2, 3};
  span_holder instance{std::span<int>{storage}};
  auto sequence =
      values.get_ref(caors::meta::make_any_ref(reflected, instance))
          .capability<caors::meta::cap::sequence, caors::meta::cap::access::read_write>()
          .value();
  REQUIRE(sequence.valid());
  CHECK(sequence.writable());

  CHECK(sequence.size() == 3);

  caors::any_ref second = sequence.at(1).try_borrow();
  REQUIRE(second.valid());
  CHECK(second.try_set(8));
  CHECK(storage[1] == 8);

  CHECK_FALSE(sequence.erase(2));
  CHECK_FALSE(sequence.insert(
      sequence.size(),
      copy_integer(values.get_type().capability<caors::meta::cap::sequence>().element_type(), 13)));
}

TEST_CASE("序列的注册绑定贯穿 Facade、View 和元素位置", "[meta][capability]") {
  namespace cap = caors::meta::cap;
  using native = std::vector<int>;
  auto binding = cap::model<cap::sequence, cap::sequence_traits<native>>::make();
  binding.data.fixed_extent = 1;
  binding.ops.insert = nullptr;
  binding.ops.erase = nullptr;
  binding.ops.move = nullptr;
  binding.ops.size = [](const void*) noexcept -> std::size_t { return 1; };
  binding.ops.element = [](const void* p, std::size_t i) noexcept -> const void* {
    const auto& values = *static_cast<const native*>(p);
    return i == 0 && !values.empty() ? &values.back() : nullptr;
  };
  binding.ops.mutable_element = nullptr;
  constexpr auto id = caors::guid::literal("65993271-36be-4bcf-991d-6078c3aca623");
  caors::meta::registry_builder builder;
  REQUIRE(builder.type<native>(caors::stable_type_id{id})
              .capability<cap::sequence>(binding)
              .commit()
              .ok());
  auto registry = builder.build().value();
  auto type = registry.resolve<native>();
  native values{11, 22};
  auto host = caors::meta::make_any_ref(type, values);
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
  static_assert(
      !std::convertible_to<decltype(caors::meta::make_any_ref(type, std::as_const(values))),
                           caors::any_ref>);
  auto other = caors::meta::registry_builder{}.build().value();
  CHECK_FALSE(facade.bind(caors::meta::make_any_ref(other.resolve<native>(), values)));
  CHECK_FALSE(type.capability<cap::sequence_identity>());
}

TEST_CASE("身份定位随 GUID 移动并在同一身份重插后恢复", "[meta][capability]") {
  namespace cap = caors::meta::cap;
  using native = caors::identified_sequence<int>;
  constexpr auto a = caors::guid::literal("d2322a40-16fe-4010-9037-f5f9b759e403");
  constexpr auto b = caors::guid::literal("5c73dfeb-22d3-43d0-9a5f-b20c7714595b");
  native values;
  REQUIRE(values.emplace(0, a, 10));
  REQUIRE(values.emplace(1, b, 20));
  auto host = caors::meta::make_any_ref(values);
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

namespace {
namespace cap = caors::meta::cap;
template <typename View>
concept structurally_writable = requires(View view, caors::meta::any value) {
  view.insert(0, std::move(value));
  view.erase(0);
  view.move(0, 1);
};
static_assert(structurally_writable<cap::sequence_view<cap::access::read_write>>);
static_assert(!structurally_writable<cap::sequence_view<cap::access::read_only>>);
} // namespace

TEST_CASE("动态序列按最终下标移动并在插入成功时消费候选", "[meta][capability]") {
  using namespace caors::meta;
  auto registry = registry_builder{}.build().value();
  auto other = registry_builder{}.build().value();
  auto check = [&]<typename C>(C values) {
    auto type = registry.resolve<C>();
    auto facade = type.template capability<cap::sequence>();
    REQUIRE(facade.resizable());
    REQUIRE(facade.reorderable());
    auto view =
        facade.template bind<cap::access::read_write>(caors::meta::make_any_ref(type, values))
            .value();
    int n = 5;
    auto value = any::copy_from_raw(registry.resolve<int>(), &n);
    auto foreign = any::copy_from_raw(other.resolve<int>(), &n);
    CHECK_FALSE(view.insert(5, std::move(value)));
    CHECK_FALSE(view.insert(4, std::move(foreign)));
    REQUIRE(value);
    REQUIRE(foreign);
    REQUIRE(view.insert(4, std::move(value)));
    CHECK_FALSE(value);
    CHECK_FALSE(view.erase(5));
    REQUIRE(view.erase(4));
    CHECK_FALSE(view.move(0, 4));
    REQUIRE(view.move(1, 3));
    CHECK(std::ranges::equal(values, std::array{1, 3, 4, 2}));
    REQUIRE(view.move(3, 0));
    REQUIRE(view.move(0, 0));
    CHECK(std::ranges::equal(values, std::array{2, 1, 3, 4}));
    value = any::copy_from_raw(registry.resolve<int>(), &n);
    REQUIRE(view.insert(2, std::move(value)));
    CHECK(std::ranges::equal(values, std::array{2, 1, 5, 3, 4}));
  };
  check(std::vector<int>{1, 2, 3, 4});
  check(std::deque<int>{1, 2, 3, 4});
  check(std::list<int>{1, 2, 3, 4});
  check(std::forward_list<int>{1, 2, 3, 4});
  check(caors::small_vector<int, 2>{1, 2, 3, 4});
}

TEST_CASE("链表依次借用原生节点并在访问器拒绝时停止", "[meta][capability]") {
  auto check = []<typename C>(const C& values) {
    auto native = caors::meta::resolve<C>();
    auto binding = caors::meta::cap::detail::selected_binding<cap::sequence>(native);
    auto storage = cap::detail::selected_bulk(*binding);
    REQUIRE(storage);
    REQUIRE(storage->walk);
    auto next = values.begin();
    auto visit = [&](const void* value) {
      CHECK(value == std::addressof(*next));
      return ++next != std::next(values.begin(), 2);
    };
    CHECK_FALSE(storage->walk(&values, &visit, [](void* context, const void* value) {
      return (*static_cast<decltype(visit)*>(context))(value);
    }));
    CHECK(next == std::next(values.begin(), 2));
    auto custom = *binding;
    CHECK(cap::detail::selected_bulk(custom) == storage);
    custom.ops.erase = nullptr;
    CHECK_FALSE(cap::detail::selected_bulk(custom));
  };
  check(std::list<int>{5, 1, 3});
  check(std::forward_list<int>{5, 1, 3});
}

TEST_CASE("身份批量替换同时校验位置和 GUID 绑定", "[meta][capability]") {
  using native = caors::identified_sequence<int>;
  const auto type = caors::meta::resolve<native>();
  auto sequence = *caors::meta::cap::detail::selected_binding<cap::sequence>(type);
  auto identity = *caors::meta::cap::detail::selected_binding<cap::sequence_identity>(type);
  REQUIRE(identity.data.select_replace);
  REQUIRE(identity.data.select_replace(sequence, identity));
  SECTION("位置操作被覆盖") { sequence.ops.mutable_element = nullptr; }
  SECTION("身份操作被覆盖") { identity.ops.insert = nullptr; }
  CHECK_FALSE(identity.data.select_replace(sequence, identity));
}

TEST_CASE("定长数组和借用区间按元素可写性声明重排能力", "[meta][capability]") {
  using namespace caors::meta;
  std::array<int, 3> storage{1, 2, 3};
  auto array = caors::meta::make_any_ref(storage);
  auto facade = array.get_type().capability<cap::sequence>();
  CHECK(facade.fixed_extent() == 3);
  CHECK_FALSE(facade.resizable());
  REQUIRE(facade.reorderable());
  auto view = facade.bind<cap::access::read_write>(array).value();
  CHECK_FALSE(view.erase(0));
  REQUIRE(view.move(0, 2));
  CHECK((storage == std::array{2, 3, 1}));
  std::span<int> span{storage};
  auto dynamic = caors::meta::make_any_ref(span).get_type().capability<cap::sequence>();
  CHECK(dynamic.fixed_extent() == cap::dynamic_sequence_size);
  CHECK_FALSE(dynamic.resizable());
  CHECK(dynamic.reorderable());
  std::span<const int> frozen{storage};
  CHECK_FALSE(
      caors::meta::make_any_ref(frozen).get_type().capability<cap::sequence>().reorderable());
  std::vector<bool> bits{true, false, false};
  auto bit_view =
      caors::meta::make_any_ref(bits).capability<cap::sequence, cap::access::read_write>().value();
  REQUIRE(bit_view.move(0, 2));
  REQUIRE(bit_view.insert(1, make_any<bool>(true)));
  CHECK((bits == std::vector<bool>{false, true, false, true}));
}

TEST_CASE("带身份的序列只允许提供唯一 GUID 的插入并保持移动后的定位", "[meta][capability]") {
  using namespace caors::meta;
  constexpr auto a = caors::guid::literal("d2322a40-16fe-4010-9037-f5f9b759e403");
  constexpr auto b = caors::guid::literal("5c73dfeb-22d3-43d0-9a5f-b20c7714595b");
  caors::identified_sequence<int> values;
  REQUIRE(values.emplace(0, a, 10));
  auto host = caors::meta::make_any_ref(values);
  CHECK(host.get_type().capability<cap::sequence>().resizable());
  auto sequence = host.capability<cap::sequence, cap::access::read_write>().value();
  auto identity = host.capability<cap::sequence_identity, cap::access::read_write>().value();
  auto value = make_any<int>(20);
  CHECK_FALSE(sequence.insert(1, std::move(value)));
  CHECK_FALSE(identity.insert(1, {}, std::move(value)));
  CHECK_FALSE(identity.insert(1, a, std::move(value)));
  CHECK_FALSE(identity.insert(2, b, std::move(value)));
  REQUIRE(value);
  REQUIRE(identity.insert(1, b, std::move(value)));
  CHECK_FALSE(value);
  auto location = identity.find(b);
  REQUIRE(sequence.move(1, 0));
  CHECK(identity.find_index(b) == 0);
  CHECK(location.try_borrow_const().data() == values.find(b));
  REQUIRE(sequence.erase(0));
  CHECK_FALSE(location.available());
  CHECK(identity.identity_at(0) == a);
}

TEST_CASE("显式身份绑定限制普通序列视图插入元素", "[meta][capability]") {
  using namespace caors::meta;
  using native = std::vector<int>;
  cap::binding<cap::sequence_identity> binding{};
  constexpr auto id = caors::guid::literal("d2322a40-16fe-4010-9037-f5f9b759e403");
  binding.ops.identity_at = [](const void* p, std::size_t i) noexcept {
    return i == 0 && !static_cast<const native*>(p)->empty()
               ? caors::guid::literal("d2322a40-16fe-4010-9037-f5f9b759e403")
               : caors::guid{};
  };
  binding.ops.find_index = [](const void* p,
                              caors::guid key) noexcept -> std::optional<std::size_t> {
    if (key == caors::guid::literal("d2322a40-16fe-4010-9037-f5f9b759e403") &&
        !static_cast<const native*>(p)->empty())
      return 0;
    return std::nullopt;
  };
  registry_builder builder;
  REQUIRE(
      builder.type<native>(caors::stable_type_id::literal("65993271-36be-4bcf-991d-6078c3aca623"))
          .capability<cap::sequence_identity>(binding)
          .commit()
          .ok());
  auto registry = builder.build().value();
  native values{1};
  auto host = caors::meta::make_any_ref(registry.resolve<native>(), values);
  CHECK(host.capability<cap::sequence_identity>().value().identity_at(0) == id);
  CHECK_FALSE(host.get_type().capability<cap::sequence>().resizable());
  auto value = any::copy_from_raw(registry.resolve<int>(), &values.front());
  auto view = host.capability<cap::sequence, cap::access::read_write>().value();
  CHECK_FALSE(view.insert(0, std::move(value)));
  REQUIRE(value);
  CHECK((values == native{1}));
}

TEST_CASE("原生数组保留逐维长度，元素访问遵守宿主权限", "[meta][capability]") {
  using namespace caors::meta;
  int matrix[2][3]{{1, 2, 3}, {4, 5, 6}};
  auto host = caors::meta::make_any_ref(matrix);
  auto outer = host.get_type().capability<cap::sequence>();
  REQUIRE(outer.fixed_extent() == 2);
  auto inner = outer.element_type().capability<cap::sequence>();
  REQUIRE(inner.fixed_extent() == 3);
  auto rows = outer.bind<cap::access::read_write>(host).value();
  auto row = inner.bind<cap::access::read_write>(rows.at(1).try_borrow()).value();
  CHECK_FALSE(inner.resizable());
  REQUIRE(inner.reorderable());
  REQUIRE(row.move(2, 0));
  CHECK(std::ranges::equal(matrix[1], std::array{6, 4, 5}));
  auto candidate = make_any<int>(8);
  REQUIRE(row.at(1).set(std::move(candidate)));
  CHECK(matrix[1][1] == 8);
  static_assert(!std::convertible_to<decltype(caors::meta::make_any_ref(std::as_const(matrix[1]))),
                                     caors::any_ref>);
}

namespace {
struct array_probe {
  using allocator_type = std::pmr::polymorphic_allocator<int>;
  explicit array_probe(allocator_type allocator = {}) : payload(16, 0, allocator) {}
  std::pmr::vector<int> payload;
};
} // namespace

TEST_CASE("拥有的原生数组按目标资源构造各维元素并在中途失败时回收", "[meta][memory]") {
  using namespace caors::meta;
  using matrix = array_probe[2][2];
  auto type = resolve<matrix>();
  auto heap = make_any(type);
  REQUIRE(heap.try_cast<const matrix>());
  CHECK((*heap.try_cast<const matrix>())[1][1].payload.size() == 16);

  caors::tests::failing_resource resource;
  auto owned = make_any(std::allocator_arg, &resource, type);
  REQUIRE(owned.try_cast<const matrix>());
  for (const auto& row : *owned.try_cast<const matrix>())
    for (const auto& element : row)
      CHECK(element.payload.get_allocator().resource() == &resource);
  // 调试标准库还可能为每个容器分配迭代器控制块。
  const auto allocations_per_matrix = resource.allocations;
  CHECK(allocations_per_matrix >= 5);
  owned.reset();
  CHECK(resource.bytes_in_use == 0);
#if CAORS_HAS_EXCEPTIONS
  resource.fail_at = resource.allocations + allocations_per_matrix;
  REQUIRE_THROWS_AS(make_any(std::allocator_arg, &resource, type), std::bad_alloc);
  CHECK(resource.bytes_in_use == 0);
#endif
}
