// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/cap/associative.h"
#include "caors/meta/cap/enumeration.h"
#include "caors/meta/cap/intrinsic_traits.h"
#include "caors/meta/cap/optional.h"
#include "caors/meta/cap/scalar.h"
#include "caors/meta/cap/sequence.h"
#include "caors/meta/cap/set.h"
#include "caors/meta/cap/tuple.h"
#include "caors/meta/cap/variant.h"
#include "caors/meta/cap/wrapper/std.h"
#include "caors/meta/query.h"

#include <catch2/catch_all.hpp>

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <variant>
#include <vector>

namespace {

struct recursive_wrapper {};

enum class static_type_enum : int {
  negative = -1,
  positive = 7,
};

using caors::type_id_of;

} // namespace

template <> struct caors::meta::cap::wrapper_traits<recursive_wrapper> {
  using wrapped_type = recursive_wrapper;
  static constexpr bool is_wrapper = true;
  static constexpr bool nullable = false;
  static constexpr auto semantics = caors::meta::cap::wrapper_semantics::inline_value;
};

TEST_CASE("自引用包装类型按需解析目标描述", "[meta]") {
  const auto wrapper = caors::meta::resolve<recursive_wrapper>();
  REQUIRE(wrapper);
  REQUIRE(wrapper.indirect());
  CHECK(wrapper.wrapped_type().same_context_type(wrapper));
}

TEST_CASE("meta static type data - detects incompatible runtime models", "[meta]") {
  const auto* expected = caors::meta::detail::native_descriptor_of<int>();
  REQUIRE(expected);
  CHECK(expected->matches(*expected));
  auto incompatible = *expected;
  ++incompatible.size;
  CHECK_FALSE(expected->matches(incompatible));
}

TEST_CASE("meta static type data - scalar capability describes primitive aliases and strings",
          "[meta]") {
  const caors::meta::type int_type = caors::meta::resolve<int>();
  REQUIRE(int_type.valid());
  CHECK(int_type.valid());
  CHECK(int_type.is_scalar());
  CHECK(int_type.scalar() == caors::meta::cap::scalar_kind::signed_integer);

  int number = 32;
  const auto integer = caors::meta::any_ref::from(number).capability<caors::meta::cap::scalar>();
  REQUIRE(integer);
  std::int64_t signed_value = 0;
  CHECK(integer->read(signed_value));
  CHECK(signed_value == 32);

  if constexpr (std::is_same_v<std::int32_t, int>) {
    CHECK(caors::meta::resolve<std::int32_t>().id() == int_type.id());
  } else {
    const caors::meta::type i32_type = caors::meta::resolve<std::int32_t>();
    CHECK(i32_type.is_scalar());
    CHECK(i32_type.scalar() == caors::meta::cap::scalar_kind::signed_integer);
  }

  const caors::meta::type std_string_type = caors::meta::resolve<std::string>();
  const caors::meta::type caors_string_type = caors::meta::resolve<caors::string>();
  REQUIRE(std_string_type.valid());
  REQUIRE(caors_string_type.valid());
  CHECK(std_string_type.id() != caors_string_type.id());
  CHECK(std_string_type.scalar() == caors::meta::cap::scalar_kind::string);
  CHECK(caors_string_type.scalar() == caors::meta::cap::scalar_kind::string);

  caors::string text = "Ada";
  const auto scalar_text = caors::meta::any_ref::from(text).capability<caors::meta::cap::scalar>();
  REQUIRE(scalar_text);
  std::string_view view;
  CHECK(scalar_text->read(view));
  CHECK(view == "Ada");
}

TEST_CASE("meta static type data - enum capability describes integer conversion", "[meta]") {
  const caors::meta::type type = caors::meta::resolve<static_type_enum>();
  REQUIRE(type.valid());
  CHECK(type.capability<caors::meta::cap::enumeration>());

  namespace cap = caors::meta::cap;
  auto facade = type.capability<cap::enumeration>();
  REQUIRE(facade);
  CHECK(facade.is_signed());
  static_type_enum value = static_type_enum::positive;
  auto view = facade.bind<cap::access::read_write>(caors::meta::any_ref::from(value));
  REQUIRE(view);
  CHECK(view->read() == cap::enumeration_number{std::int64_t{7}});
  CHECK(view->write(std::int64_t{-1}));
  CHECK(value == static_type_enum::negative);
}

TEST_CASE("描述指向只读值的智能指针无需实例化写入操作", "[meta]") {
  namespace meta = caors::meta;
  const auto pointer = meta::resolve<std::shared_ptr<const int>>();
  REQUIRE(pointer);
  CHECK(pointer.wrapped_type().id() == type_id_of<int>());
  CHECK(pointer.wrapper() == meta::wrapper_semantics::inline_value);
  CHECK(pointer.indirect());
  CHECK(pointer.nullable());
  CHECK_FALSE(pointer.capability<meta::cap::optional>());
}

TEST_CASE("裸指针保留指向类型，optional 通过独立能力提供元素类型", "[meta]") {
  const auto pointer = caors::meta::resolve<int*>();
  REQUIRE(pointer);
  CHECK(pointer.indirect());
  CHECK(pointer.wrapped_type().id() == type_id_of<int>());
  CHECK_FALSE(pointer.capability<caors::meta::cap::optional>());

  const auto optional =
      caors::meta::resolve<std::optional<int>>().capability<caors::meta::cap::optional>();
  REQUIRE(optional);
  CHECK(optional.value_type().id() == type_id_of<int>());
}

TEST_CASE("meta static type data - sequence set and associative capabilities describe containers",
          "[meta]") {
  auto sequence = caors::meta::resolve<std::vector<int>>().capability<caors::meta::cap::sequence>();
  REQUIRE(sequence);
  CHECK(sequence.element_type().id() == type_id_of<int>());
  std::vector<int> values{1, 2, 3};
  auto view = sequence.bind(caors::meta::any_ref::from(values));
  REQUIRE(view);
  CHECK(view->size() == 3);
  CHECK(view->at(1).try_borrow_const().data() == &values[1]);

  std::set<int> keys{4, 5};
  const auto set = caors::meta::resolve<decltype(keys)>().capability<caors::meta::cap::set>();
  REQUIRE(set);
  CHECK(set.key_type().id() == type_id_of<int>());
  CHECK(set.bind(caors::meta::any_ref::from(keys)).value().size() == 2);

  std::map<int, std::string> values_by_key{{7, "seven"}};
  const auto map =
      caors::meta::resolve<decltype(values_by_key)>().capability<caors::meta::cap::associative>();
  REQUIRE(map);
  CHECK(map.key_type().id() == type_id_of<int>());
  CHECK(map.mapped_type().id() == type_id_of<std::string>());
  CHECK(map.bind(caors::meta::any_ref::from(values_by_key)).value().size() == 1);
}

TEST_CASE("meta static type data - pair tuple and variant capabilities describe heterogeneous values",
          "[meta]") {
  std::pair<int, std::string> pair{3, "three"};
  auto pair_view = caors::meta::any_ref::from(pair)
                       .capability<caors::meta::cap::tuple, caors::meta::cap::access::read_write>()
                       .value();
  REQUIRE(pair_view);
  CHECK(pair_view.get_type().capability<caors::meta::cap::tuple>().element_type(0).id() ==
        type_id_of<int>());
  CHECK(pair_view.get_type().capability<caors::meta::cap::tuple>().element_type(1).id() ==
        type_id_of<std::string>());
  CHECK(pair_view.at(0).data() == &pair.first);
  CHECK(pair_view.at(1).data() == &pair.second);

  std::tuple<int, std::string, double> tuple{1, "one", 1.5};
  auto tuple_view = caors::meta::any_ref::from(tuple)
                        .capability<caors::meta::cap::tuple, caors::meta::cap::access::read_write>()
                        .value();
  REQUIRE(tuple_view);
  REQUIRE(tuple_view.size() == 3);
  REQUIRE(tuple_view.get_type().capability<caors::meta::cap::tuple>().element_type(0));
  REQUIRE(tuple_view.get_type().capability<caors::meta::cap::tuple>().element_type(1));
  REQUIRE(tuple_view.get_type().capability<caors::meta::cap::tuple>().element_type(2));
  CHECK(tuple_view.get_type().capability<caors::meta::cap::tuple>().element_type(0).id() ==
        type_id_of<int>());
  CHECK(tuple_view.get_type().capability<caors::meta::cap::tuple>().element_type(1).id() ==
        type_id_of<std::string>());
  CHECK(tuple_view.get_type().capability<caors::meta::cap::tuple>().element_type(2).id() ==
        type_id_of<double>());
  CHECK(tuple_view.at(0).data() == &std::get<0>(tuple));
  CHECK(tuple_view.at(1).data() == &std::get<1>(tuple));

  using variant_type = std::variant<int, std::string>;
  auto facade = caors::meta::resolve<variant_type>().capability<caors::meta::cap::variant>();
  REQUIRE(facade);
  REQUIRE(facade.alternative_count() == 2);
  CHECK(facade.alternative_type(0).id() == type_id_of<int>());
  CHECK(facade.alternative_type(1).id() == type_id_of<std::string>());
  variant_type variant{std::string{"text"}};
  auto active = facade.bind(caors::meta::any_ref::from(variant)).value();
  CHECK(active.index() == 1);
  CHECK(active.value().try_borrow_const().data() == &std::get<1>(variant));
}
