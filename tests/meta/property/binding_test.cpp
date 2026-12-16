// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/registry_builder.h"
#include <catch2/catch_all.hpp>

namespace {
using namespace caors;
constexpr auto base_id = guid::literal("09bdc8c1-6827-4f33-847e-145966808426");
constexpr auto derived_id = guid::literal("a4ef29ea-50ec-443d-8196-ef4214a22ae3");

struct checked_property {
  mutable int number = 4;
  mutable int reads{};
  int writes{};
  int& get() const {
    ++reads;
    return number;
  }
  int snapshot() const {
    ++reads;
    return number;
  }
  bool set(int v) {
    ++writes;
    if (v < 0)
      return false;
    number = v;
    return true;
  }
};

TEST_CASE("属性权限查询不求值，显式可写借用仍通过正式 setter 执行 set", "[meta][property]") {
  meta::registry_builder builder;
  REQUIRE(builder.type<checked_property>(caors::stable_type_id{derived_id})
              .property<&checked_property::get, &checked_property::set>("checked")
              .property<&checked_property::get, &checked_property::set>("editable")(
                  meta::allow_mutable_borrow{})
              .property<&checked_property::snapshot>("snapshot")
              .commit()
              .ok());
  auto registry = builder.build().value();
  checked_property object;
  auto host = meta::make_any_ref(registry.resolve<checked_property>(), object);
  auto checked = host.get_type().find_property("checked").bind(host);
  auto field = host.get_type().find_property("editable");
  auto editable = field.bind(host);
  const auto checked_permissions = host.get_type().find_property("checked").permissions();
  REQUIRE(checked_permissions);
  CHECK(checked_permissions->borrow_const);
  CHECK_FALSE(checked_permissions->borrow);
  const auto editable_permissions = field.permissions();
  REQUIRE(editable_permissions);
  CHECK(editable_permissions->borrow_const);
  CHECK(editable_permissions->borrow);
  CHECK_FALSE(checked.borrowable());
  CHECK(checked.borrowable_const());
  REQUIRE(editable.borrowable());
  const auto readonly = field.bind(host.as_const());
  CHECK(readonly.borrowable_const());
  CHECK_FALSE(readonly.borrowable());
  CHECK_FALSE(readonly.writable());
  auto snapshot = host.get_type().find_property("snapshot").bind(host);
  CHECK(snapshot.readable());
  CHECK_FALSE(snapshot.borrowable_const());
  CHECK(object.reads == 0);
  int invalid = -1;
  CHECK_FALSE(editable.set(meta::make_any_ref(registry.resolve<int>(), invalid)));
  CHECK(object.writes == 1);
  CHECK(object.number == 4);
  CHECK(object.reads == 0);
  REQUIRE(snapshot.read());
  CHECK(object.reads == 1);
  REQUIRE(editable.try_borrow().try_set(9));
  CHECK(object.number == 9);
  CHECK(object.writes == 1);
}

TEST_CASE("可写借用选项拒绝按值 getter", "[meta][property]") {
  meta::registry_builder builder;
  CHECK(builder.type<checked_property>(caors::stable_type_id{derived_id})
            .property<&checked_property::snapshot>("snapshot")(meta::allow_mutable_borrow{})
            .commit() == meta::registration_errc::invalid_field);
}

struct derived_property : checked_property {
  int other{};
};

TEST_CASE("冻结拒绝派生类型重复声明继承属性，返回冲突字段", "[meta][property]") {
  meta::registry_builder builder;
  REQUIRE(builder.type<checked_property>(caors::stable_type_id{base_id})
              .property<&checked_property::number>("number")
              .commit()
              .ok());
  REQUIRE(builder.type<derived_property>(caors::stable_type_id{derived_id})
              .base<checked_property>()
              .property<&derived_property::other>("number")
              .commit()
              .ok());
  for (int attempt = 0; attempt < 2; ++attempt) {
    const auto result = builder.build();
    REQUIRE_FALSE(result);
    CHECK(result.error().cause == meta::registration_errc::duplicate_field);
    CHECK(result.error().target == type_id_of<derived_property>());
    CHECK(result.error().property.view() == "number");
  }
}

} // namespace
