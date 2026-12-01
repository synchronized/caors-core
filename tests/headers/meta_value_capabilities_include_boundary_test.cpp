// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include <caors/meta/cap/sequence.h>
#include <caors/meta/value/any_ref.h>
#include <caors/meta/value/capabilities.h>

#include <catch2/catch_all.hpp>

#include <vector>

TEST_CASE("headers - meta value capabilities expose type facade", "[headers]") {
  std::vector<int> values{1, 2, 3};

  caors::meta::sequence_capability sequence =
      caors::meta::resolve<std::vector<int>>().get_capability<caors::meta::sequence_capability>();
  REQUIRE(sequence);

  caors::meta::sequence_view view = sequence.bind(caors::meta::any_ref::from(values));
  REQUIRE(view);
  REQUIRE(view.size().has_value());
  CHECK(*view.size() == 3);
}

namespace {
struct type_only_contract;
struct other_contract;
template <typename C> class type_only_facade : public caors::meta::cap::type_capability_base<C> {
  friend class caors::meta::type;
  using base = caors::meta::cap::type_capability_base<C>;
  using base::base;

public:
  type_only_facade() = default;
};
struct type_only_contract {
  struct ops_type {};
  using facade_type = type_only_facade<type_only_contract>;
};
struct other_contract {
  using ops_type = type_only_contract::ops_type;
  using facade_type = type_only_facade<other_contract>;
};
template <typename C>
concept host_queryable = requires(caors::meta::any_ref host) { host.template capability<C>(); };
static_assert(!host_queryable<type_only_contract>);
static_assert(
    std::is_same_v<decltype(caors::meta::cap::capability_binding<type_only_contract>{}.data),
                   caors::meta::cap::empty_data>);
} // namespace

TEST_CASE("类型级协议使用独立身份且无需对象视图", "[headers][capability]") {
  namespace cap = caors::meta::cap;
  CHECK(cap::contract_id<type_only_contract>() != cap::contract_id<other_contract>());
  CHECK_FALSE(caors::meta::resolve<int>().capability<type_only_contract>());
  std::vector<int> values{7};
  auto view = caors::meta::any_ref::from(values).capability<cap::sequence>();
  REQUIRE(view);
  CHECK(view->at(0).try_borrow_const().data() == &values.front());
}
