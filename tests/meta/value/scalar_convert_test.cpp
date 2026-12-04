// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/cap/scalar/model.h"
#include "caors/meta/registry_builder.h"
#include "caors/meta/value/value_ref.h"

#include <catch2/catch_all.hpp>
#include <limits>

namespace {
using namespace caors;

struct meter {
  std::int8_t stored = 1;
  mutable int reads = 0;
  int writes = 0;
  std::int8_t get() const {
    ++reads;
    return stored;
  }
  bool install(std::int8_t v) {
    ++writes;
    if (v == 13)
      return false;
    stored = v;
    return true;
  }
};

struct quantity {
  explicit quantity(std::int64_t n) : number(n) {}
  std::int64_t number;
};
struct quantity_traits {
  using value_type = quantity;
  using canonical_type = std::int64_t;
  static constexpr bool enabled = true;
  static bool read(const quantity& q, canonical_type& out) noexcept {
    out = q.number;
    return true;
  }
  static result<quantity> construct(canonical_type value) {
    if (value < 0)
      return caors::unexpected{error{meta::registration_errc::invalid_argument}};
    return quantity{value};
  }
};

TEST_CASE("标量转换经过正式 setter，预检和只写位置均不读旧值", "[meta][scalar]") {
  meta::registry_builder builder;
  constexpr auto id = guid::literal("ed3ce41f-e501-4355-9b65-043e433d6fa8");
  REQUIRE_FALSE(builder.type<meter>(id)
                    .property<nullptr, &meter::install>("write")
                    .property<&meter::get, &meter::install>("both")
                    .commit());
  auto registry = builder.build().value();
  meter object;
  auto owner = registry.resolve<meter>();
  auto location = [&](const char* name) {
    auto binding = meta::property_binding::bind(registry, owner, string_name{name}).value();
    return meta::value_ref::property(binding, meta::any_ref::from(owner, &object));
  };
  auto target = location("write");
  CHECK(target.writable());
  CHECK_FALSE(target.readable());
  CHECK_FALSE(target.const_borrowable());
  CHECK_FALSE(target.read());
  auto convert = [&](const meta::value_ref& slot, double n) {
    return meta::scalar_convert(slot, meta::any_ref::from(registry.resolve<double>(), &n));
  };
  REQUIRE(convert(target, 127.0));
  CHECK_FALSE(convert(target, 128.0));
  CHECK_FALSE(convert(target, 3.5));
  CHECK(object.writes == 1);
  CHECK_FALSE(convert(target, 13.0));
  CHECK(object.writes == 2);
  CHECK(object.stored == 127);
  REQUIRE(convert(location("both"), -128.0));
  CHECK(object.reads == 0);
  CHECK(object.writes == 3);
  CHECK(object.stored == -128);
}

TEST_CASE("标量转换检查浮点有效位、整数上界和规范类型", "[meta][scalar]") {
  auto registry = meta::registry_builder{}.build().value();
  auto convert = [&]<typename To, typename From>(To& destination, From input) {
    auto target =
        meta::value_ref::direct(meta::any_ref::from(registry.resolve<To>(), &destination));
    return meta::scalar_convert(target, meta::any_ref::from(registry.resolve<From>(), &input));
  };
  float f = 0;
  REQUIRE(convert(f, (1U << 24) + 2));
  CHECK_FALSE(convert(f, (1U << 24) + 1));
  CHECK_FALSE(convert(f, 0x1p-150));
  CHECK_FALSE(convert(f, true));
  CHECK_FALSE(convert(f, std::string_view{"2"}));
  CHECK(f == 16777218.0f);
  std::uint64_t u = 0;
  REQUIRE(convert(u, 0x1.fffffffffffffp63));
  CHECK_FALSE(convert(u, 0x1p64));
  CHECK_FALSE(convert(u, -1));
  CHECK_FALSE(convert(u, std::numeric_limits<double>::quiet_NaN()));
  CHECK_FALSE(convert(u, std::numeric_limits<double>::infinity()));
  CHECK(u == (std::numeric_limits<std::uint64_t>::max)() - 2047);
  bool b = false;
  CHECK_FALSE(convert(b, 1));
  CHECK_FALSE(b);
}

TEST_CASE("本代标量构造操作支持无默认构造的目标", "[meta][scalar]") {
  using scalar = meta::cap::scalar;
  meta::registry_builder builder;
  constexpr auto id = guid::literal("351b91df-8f66-46b7-87de-bf1af35f39cf");
  REQUIRE_FALSE(builder.type<quantity>(id)
                    .capability<scalar>(meta::cap::model<scalar, quantity_traits>::make())
                    .commit());
  auto registry = builder.build().value();
  quantity stored{5};
  auto target = meta::value_ref::direct(meta::any_ref::from(registry.resolve<quantity>(), &stored));
  double input = 8;
  auto source = meta::any_ref::from(registry.resolve<double>(), &input);
  REQUIRE(meta::scalar_convert(target, source));
  CHECK(stored.number == 8);
  input = -1;
  CHECK_FALSE(meta::scalar_convert(target, source));
  CHECK(stored.number == 8);
}
} // namespace
