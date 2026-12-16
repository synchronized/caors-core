// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/cap/tuple.h"
#include "caors/meta/cap/tuple/model.h"
#include "caors/meta/registry_builder.h"

#include <array>
#include <catch2/catch_all.hpp>
#include <concepts>
#include <tuple>
#include <utility>

TEST_CASE("空 tuple 可绑定且所有位置均越界", "[meta][tuple]") {
  namespace meta = caors::meta;
  std::tuple<> empty;
  const auto host = meta::make_any_ref(empty);
  const auto facade = host.get_type().capability<meta::cap::tuple>();
  REQUIRE(facade);
  CHECK(facade.size() == 0);
  CHECK_FALSE(facade.element_type(0));
  auto view = facade.bind(host).value();
  CHECK(view.size() == 0);
  CHECK_FALSE(view.at(0));
}

TEST_CASE("异质 tuple 与二元组按位置约束写入", "[meta][tuple]") {
  namespace meta = caors::meta;
  auto check = [](auto& value) {
    using contract = meta::cap::tuple;
    auto host = meta::make_any_ref(value);
    auto facade = host.get_type().template capability<contract>();
    REQUIRE(facade);
    CHECK(facade.size() == 2);
    CHECK(facade.element_type(0).id() == caors::type_id_of<int>());
    CHECK(facade.element_type(1).id() == caors::type_id_of<double>());
    auto view = facade.template bind<meta::cap::access::read_write>(host).value();
    CHECK(view.as_const().at(0).data() == &std::get<0>(value));
    CHECK_FALSE(view.at(0));
    CHECK_FALSE(view.at(0).try_set(11));
    CHECK_FALSE(view.at(1).try_set(11));
    REQUIRE(view.at(1).try_set(4.5));
    CHECK(std::get<1>(value) == 4.5);
    CHECK_FALSE(view.at(2));
    CHECK_FALSE(view.as_const().at(1).writable());
    auto read_only = meta::make_any_ref(std::as_const(value));
    static_assert(!requires { facade.template bind<meta::cap::access::read_write>(read_only); });
    CHECK_FALSE(facade.bind(read_only).value().at(1).writable());
  };
  std::tuple<const int, double> tuple{3, 1.5};
  static_assert(std::same_as<decltype(meta::cap::tuple_traits<decltype(tuple)>::element<0>(tuple)),
                             const int*>);
  check(tuple);
  std::pair<const int, double> pair{7, 2.5};
  static_assert(
      std::same_as<decltype(meta::cap::pair_traits<decltype(pair)>::first(pair)), const int*>);
  check(pair);
  const int first = 3;
  double second = 1.5;
  auto tied = std::tie(first, second);
  check(tied);
  CHECK(second == 4.5);

  std::array<int, 2> array{};
  CHECK_FALSE(meta::resolve<decltype(array)>().capability<meta::cap::tuple>());
}

TEST_CASE("位置视图使用宿主注册代选择的绑定", "[meta][tuple]") {
  namespace meta = caors::meta;
  namespace cap = meta::cap;
  using pair = std::pair<int, double>;
  using model = cap::model<cap::tuple, cap::tuple::traits_type<pair>>;
  // 调换两个位置，让视图绕过注册代、直接使用原生操作表的错误可见。
  static const auto swapped = [] {
    auto binding = model::make();
    return std::array{binding.ops.elements[1], binding.ops.elements[0]};
  }();
  meta::registry_builder types;
  REQUIRE(types
              .type<pair>(caors::stable_type_id::literal("d7357786-e420-4ed9-a84c-4dc7407ff014"),
                          meta::resolve<pair>().name().view())
              .capability(cap::binding<cap::tuple>{cap::tuple_ops{swapped}})
              .commit()
              .ok());
  auto registry = types.build().value();
  pair source{1, 3.5};
  const auto type = registry.resolve<pair>();
  const auto host = meta::make_any_ref(type, source);
  auto facade = type.capability<cap::tuple>();
  CHECK(facade.element_type(0).same_context_type(registry.resolve<double>()));
  auto first = facade.bind(host).value().at(0);
  CHECK(first.data() == &source.second);
  CHECK(facade.bind(host).value().at(1).data() == &source.first);
  const auto intrinsic = meta::make_any_ref(source);
  CHECK_FALSE(facade.bind(intrinsic));
  CHECK(intrinsic.capability<cap::tuple>().value().at(0).data() == &source.first);
}
