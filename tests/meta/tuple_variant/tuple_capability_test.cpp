// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/cap/tuple.h"
#include "caors/meta/cap/tuple/model.h"
#include "caors/meta/registry_builder.h"
#include "caors/meta/value/view_factory.h"

#include <array>
#include <catch2/catch_all.hpp>
#include <tuple>
#include <utility>

TEST_CASE("空 tuple 可绑定且所有位置均越界", "[meta][tuple]") {
  namespace meta = caors::meta;
  std::tuple<> empty;
  const auto host = meta::any_ref::from(empty);
  const auto facade = host.get_type().capability<meta::cap::tuple>();
  REQUIRE(facade);
  CHECK(facade.size() == 0);
  CHECK_FALSE(facade.element_type(0));
  auto view = facade.bind(host).value();
  CHECK(view.size() == 0);
  CHECK_FALSE(view.at(0));
  auto legacy = meta::make_tuple_view(host);
  REQUIRE(legacy);
  CHECK_FALSE(legacy.get_element_type(0));
  CHECK_FALSE(legacy.element_ref(0));
}

TEST_CASE("异质 tuple 与二元组按位置约束写入", "[meta][tuple]") {
  namespace meta = caors::meta;
  auto check = [](auto& value) {
    using contract = meta::cap::tuple;
    auto host = meta::any_ref::from(value);
    auto facade = host.get_type().template capability<contract>();
    REQUIRE(facade);
    CHECK(facade.size() == 2);
    CHECK(facade.element_type(0).id() == caors::runtime_type_of<int>());
    CHECK(facade.element_type(1).id() == caors::runtime_type_of<double>());
    auto view = facade.template bind<meta::cap::access::read_write>(host).value();
    CHECK(view.at(0).data() == &std::get<0>(value));
    CHECK_FALSE(view.at(0).writable());
    CHECK_FALSE(view.at(0).try_set(11));
    CHECK_FALSE(view.at(1).try_set(11));
    REQUIRE(view.at(1).try_set(4.5));
    CHECK(std::get<1>(value) == 4.5);
    CHECK_FALSE(view.at(2));
    CHECK_FALSE(view.as_const().at(1).writable());
    auto read_only = meta::any_ref::from_const(value);
    static_assert(!requires { facade.template bind<meta::cap::access::read_write>(read_only); });
    auto legacy = meta::make_tuple_view(read_only);
    CHECK_FALSE(legacy.element_ref(1).writable());
  };
  std::tuple<const int, double> tuple{3, 1.5};
  check(tuple);
  std::pair<const int, double> pair{7, 2.5};
  check(pair);
  auto legacy_pair = meta::make_pair_view(meta::any_ref::from(pair));
  REQUIRE(legacy_pair);
  CHECK_FALSE(legacy_pair.set_first(meta::any::from(1)));
  CHECK(legacy_pair.set_second(meta::any::from(8.0)));
  CHECK(pair.second == 8.0);
  CHECK_FALSE(meta::make_pair_view(meta::any_ref::from(tuple)));

  const int first = 3;
  double second = 1.5;
  auto tied = std::tie(first, second);
  check(tied);
  CHECK(second == 4.5);

  std::array<int, 2> array{};
  CHECK_FALSE(meta::resolve<decltype(array)>().capability<meta::cap::tuple>());
}

TEST_CASE("两个旧视图使用宿主注册代选择的位置绑定", "[meta][tuple]") {
  namespace meta = caors::meta;
  namespace cap = meta::cap;
  using pair = std::pair<int, double>;
  using model = cap::capability_model<cap::tuple, cap::tuple::traits_type<pair>>;
  // 调换两个位置，让视图绕过注册代、直接使用原生操作表的错误可见。
  static const auto swapped = [] {
    auto binding = model::make();
    return std::array{binding.ops.elements[1], binding.ops.elements[0]};
  }();
  meta::registry_builder types;
  REQUIRE_FALSE(types
                    .type<pair>(caors::guid::literal("d7357786-e420-4ed9-a84c-4dc7407ff014"),
                                meta::resolve<pair>().name().view())
                    .capability(cap::capability_binding<cap::tuple>{cap::tuple_ops{swapped}})
                    .commit());
  auto registry = types.build().value();
  pair source{1, 3.5};
  const auto type = registry.resolve<pair>();
  const auto host = meta::any_ref::from(type, &source);
  auto facade = type.capability<cap::tuple>();
  CHECK(facade.element_type(0).same_context_type(registry.resolve<double>()));
  auto first = facade.bind(host).value().at(0);
  CHECK(first.data() == &source.second);
  CHECK(meta::make_tuple_view(host).element_ref(0).data() == first.data());
  auto legacy_pair = meta::make_pair_view(host);
  CHECK(legacy_pair.first_ref().data() == first.data());
  CHECK(legacy_pair.second_ref().data() == &source.first);
  const auto intrinsic = meta::any_ref::from(source);
  CHECK_FALSE(facade.bind(intrinsic));
  CHECK(meta::make_pair_view(intrinsic).first_ref().data() == &source.first);
}
