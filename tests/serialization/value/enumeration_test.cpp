// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/cap/enumeration.h"
#include "caors/meta/cap/enumeration/model.h"
#include "caors/meta/cap/enumeration/std.h"
#include "caors/meta/registry_builder.h"
#include "caors/serialization/plan_set.h"

#include <catch2/catch_all.hpp>
#include <limits>

namespace {
enum class state : std::uint64_t { idle = 0, active = std::numeric_limits<std::uint64_t>::max() };
enum flag : signed char { disabled = -1, enabled = 2 };
using namespace caors;
using contract = meta::cap::enumeration;
template <typename E>
using model = meta::cap::capability_model<contract, meta::cap::enumeration_traits<E>>;
constexpr auto state_id = guid::literal("498d4ecb-daa9-4698-bfad-3b66a5ccfed9");
}

TEST_CASE("枚举按首名输出、接受别名并保留完整无符号数值", "[meta][serialization]") {
  using namespace caors::serialization;
  meta::registry_builder builder;
  auto binding =
      model<state>::make({{"idle", state::idle}, {"active", state::active}, {"on", state::active}});
  REQUIRE_FALSE(builder.type<state>(state_id).capability<contract>(std::move(binding)).commit());
  auto registry = builder.build().value();
  auto type = registry.resolve<state>();
  auto facade = type.capability<contract>();
  REQUIRE(facade);
  CHECK_FALSE(type.is_scalar());
  CHECK_FALSE(facade.is_signed());
  CHECK(facade.underlying_type().same_context_type(registry.resolve<std::uint64_t>()));
  REQUIRE(facade.entries().size() == 3);
  auto alias = facade.find("on");
  REQUIRE(alias);
  CHECK(std::get<std::uint64_t>(alias->value) == std::numeric_limits<std::uint64_t>::max());
  auto canonical = facade.find(alias->value);
  REQUIRE(canonical);
  CHECK(canonical->name.view() == "active");
  plan_set_builder plans{registry};
  REQUIRE_FALSE(plans.add_root(type, plan_operation::capture | plan_operation::restore_into));
  auto plan = plans.build().value().find(type).value();
  state current = state::idle;
  auto host = meta::any_ref::from(type, &current);
  REQUIRE(plan.restore_into(host, core::value{std::string_view{"on"}}));
  CHECK(current == state::active);
  CHECK(plan.capture(host).value() == core::value{std::string_view{"active"}});
  CHECK_FALSE(plan.restore_into(host, core::value{std::string_view{"missing"}}));
  CHECK(current == state::active);
  auto view = host.capability<contract, meta::cap::access::read_write>();
  REQUIRE(view);
  REQUIRE(view->write(std::uint64_t{12}));
  CHECK(view->as_const().read().value() == meta::cap::enumeration_number{std::uint64_t{12}});
  CHECK_FALSE(plan.capture(host));
}

TEST_CASE("非作用域枚举拒绝未声明值、符号错误及越界值", "[meta]") {
  meta::registry_builder builder;
  auto type_id = guid::literal("45a7023b-2212-45d9-8700-d28712521639");
  REQUIRE_FALSE(
      builder.type<flag>(type_id)
          .capability<contract>(model<flag>::make({{"disabled", disabled}, {"enabled", enabled}}))
          .commit());
  auto registry = builder.build().value();
  flag current = enabled;
  auto view = meta::any_ref::from(registry.resolve<flag>(), &current)
                  .capability<contract, meta::cap::access::read_write>();
  REQUIRE(view);
  CHECK_FALSE(view->write(std::int64_t{3}));
  CHECK_FALSE(view->write(std::int64_t{128}));
  CHECK_FALSE(view->write(std::uint64_t{2}));
  CHECK(current == enabled);
  REQUIRE(view->write(std::int64_t{-1}));
  CHECK(current == disabled);
  meta::registry_builder invalid;
  CHECK(invalid.type<state>(state_id)
            .capability<contract>(
                model<state>::make({{"same", state::idle}, {"same", state::active}}))
            .commit());
}
