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
struct label {
  int code;
};
struct editor_hidden {};
struct immovable {
  explicit immovable(int value) : value(value) {}
  immovable(const immovable&) = delete;
  int value;
};
enum flag : signed char { disabled = -1, enabled = 2 };
using namespace caors;
using contract = meta::cap::enumeration;
template <typename E> using model = meta::cap::model<contract, meta::cap::enumeration_traits<E>>;
constexpr auto state_id = guid::literal("498d4ecb-daa9-4698-bfad-3b66a5ccfed9");
}

TEST_CASE("枚举按首名输出、接受别名并保留完整无符号数值", "[meta][serialization]") {
  using namespace caors::serialization;
  meta::registry_builder builder;
  auto registration = builder.type<state>(caors::stable_type_id{state_id});
  registration.value("idle", state::idle);
  auto active = registration.value("active", state::active);
  registration.value("on", state::active)(editor_hidden{}, label{20});
  active(label{10});
  REQUIRE(registration.commit().ok());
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
  REQUIRE(alias->metadata().find<editor_hidden>());
  CHECK_FALSE(canonical->metadata().find<editor_hidden>());
  REQUIRE(alias->metadata().find<label>());
  REQUIRE(canonical->metadata().find<label>());
  CHECK(alias->metadata().find<label>()->code == 20);
  CHECK(canonical->metadata().find<label>()->code == 10);
  plan_set_builder plans{registry};
  REQUIRE(plans.add_root(type, plan_operation::capture | plan_operation::restore_into).ok());
  const auto compiled_plans = plans.build().value();
  auto plan = compiled_plans.find(type).value();
  state current = state::idle;
  auto host = meta::make_any_ref(type, current);
  REQUIRE(plan.restore_into(host, caors::value::text("on").value()));
  CHECK(current == state::active);
  CHECK(plan.capture(host).value() == caors::value::text("active").value());
  CHECK_FALSE(plan.restore_into(host, caors::value::text("missing").value()));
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
  REQUIRE(
      builder.type<flag>(caors::stable_type_id{type_id})
          .capability<contract>(model<flag>::make({{"disabled", disabled}, {"enabled", enabled}}))
          .commit()
          .ok());
  auto registry = builder.build().value();
  flag current = enabled;
  auto view = meta::make_any_ref(registry.resolve<flag>(), current)
                  .capability<contract, meta::cap::access::read_write>();
  REQUIRE(view);
  CHECK_FALSE(view->write(std::int64_t{3}));
  CHECK_FALSE(view->write(std::int64_t{128}));
  CHECK_FALSE(view->write(std::uint64_t{2}));
  CHECK(current == enabled);
  REQUIRE(view->write(std::int64_t{-1}));
  CHECK(current == disabled);
  meta::registry_builder invalid;
  CHECK(invalid.type<state>(caors::stable_type_id{state_id})
            .capability<contract>(
                model<state>::make({{"same", state::idle}, {"same", state::active}}))
            .commit()
            .failed());
}

TEST_CASE("重复枚举注解拒绝整项注册，不可移动注解可原位构造", "[meta]") {
  meta::registry_builder builder;
  auto candidate = builder.type<state>(caors::stable_type_id{state_id});
  candidate.value("active", state::active)(label{1}, label{2});
  CHECK(candidate.commit() == meta::registration_errc::duplicate_component);
  const auto published = builder.build();
  REQUIRE(published);
  REQUIRE_FALSE(published->resolve(caors::type_id_of<state>()));

  auto binding = model<state>::make({{"active", state::active}});
  auto& metadata = binding.data.entries.front().metadata();
  REQUIRE(metadata.emplace<immovable>(37).ok());
  CHECK(metadata.emplace<const immovable>(99) == meta::registration_errc::duplicate_component);
  meta::registry_builder retry;
  REQUIRE(retry.type<state>(caors::stable_type_id{state_id})
              .capability<contract>(std::move(binding))
              .commit()
              .ok());
  auto registry = retry.build().value();
  auto facade = registry.resolve<state>().capability<contract>();
  REQUIRE(facade.find("active"));
  auto* kept = facade.find("active")->metadata().find<const immovable&>();
  REQUIRE(kept);
  CHECK(kept->value == 37);
}
