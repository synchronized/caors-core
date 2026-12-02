// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/config.h"
#include "caors/meta/cap/owned_object.h"
#include "caors/meta/registry_builder.h"
#include "caors/registration.h"

#include <catch2/catch_all.hpp>
#if CAORS_HAS_EXCEPTIONS
#include "../../failing_resource.h"
#endif

namespace {
using namespace caors;
struct left {};
struct right {};
struct both : left, right {};
struct left_only : left {};
using contract = meta::cap::owned_object;
using left_owner = core::owned_object<left>;
using right_owner = core::owned_object<right>;
constexpr auto both_id = guid::literal("5c3a708f-cf36-4288-8d90-10a02571a78a");
constexpr auto left_id = guid::literal("d44d74ac-d57d-41a9-b778-4f645886a86b");
}

TEST_CASE("独占候选索引按基类和注册代隔离，重复授权不发布", "[meta][registry]") {
  meta::registry_builder builder;
  CHECK(builder.type<both>(both_id).polymorphic_as<left>().polymorphic_as<left>().commit() ==
        meta::registration_errc::duplicate_component);
  REQUIRE_FALSE(
      builder.type<both>(both_id).polymorphic_as<left>().polymorphic_as<right>().commit());
  REQUIRE_FALSE(builder.type<left_only>(left_id).polymorphic_as<left>().commit());
  auto registry = builder.build().value();
  auto for_left = registry.resolve<left_owner>().capability<contract>().candidates();
  REQUIRE(for_left.size() == 2);
  CHECK(for_left[0].id().value() < for_left[1].id().value());
  CHECK(
      (for_left[0].id() == runtime_type_of<both>() || for_left[1].id() == runtime_type_of<both>()));
  CHECK((for_left[0].id() == runtime_type_of<left_only>() ||
         for_left[1].id() == runtime_type_of<left_only>()));
  auto for_right = registry.resolve<right_owner>().capability<contract>().candidates();
  REQUIRE(for_right.size() == 1);
  CHECK(for_right.front().same_context_type(registry.resolve<both>()));

  meta::registry_builder next;
  REQUIRE_FALSE(next.type<both>(both_id).polymorphic_as<right>().commit());
  auto next_generation = next.build().value();
  CHECK(next_generation.resolve<left_owner>().capability<contract>().candidates().empty());
  left_owner host;
  auto view = meta::any_ref::from(registry.resolve<left_owner>(), &host)
                  .capability<contract, meta::cap::access::read_write>();
  REQUIRE(view);
  CHECK_FALSE(view->emplace(next_generation.resolve<both>()));
  REQUIRE(view->emplace(registry.resolve<both>()));
  CHECK(view->dynamic_type().same_context_type(registry.resolve<both>()));
}

#if CAORS_HAS_EXCEPTIONS
TEST_CASE("候选索引分配失败后可重试发布，卸载只移除本层候选", "[meta][registry]") {
  tests::failing_resource resource;
  meta::registry registry;
  REQUIRE_FALSE(registry.freeze());
  auto layer = registry.create_layer(meta::registry_layer_options{.internal_resource = &resource});
  meta::context draft{layer->get_registry()};
  meta::cap::detail::owned_candidate_declarations declarations{&resource};
  declarations.entries.push_back(
      {meta::capability_key_of<meta::cap::detail::owned_candidate_key<left_owner>>(),
       [](void* target) {
         *static_cast<left_owner*>(target) = core::make_owned_as<left, both>();
       }});
  REQUIRE_FALSE(registration::type_<both>(draft, "test.index.both")
                    .meta()
                    .capability(std::move(declarations))
                    .commit());
  meta::context context{registry};
  auto facade = meta::resolve<left_owner>(context).capability<contract>();
  REQUIRE(facade);
  CHECK(facade.candidates().empty());
  auto draft_facade = meta::resolve<left_owner>(draft).capability<contract>();
  REQUIRE(draft_facade.candidates().size() == 1);
  resource.fail_at = resource.allocations + 1;
  REQUIRE_THROWS_AS(registry.publish_layer(*layer), std::bad_alloc);
  CHECK_FALSE(layer->get_registry().frozen());
  CHECK_FALSE(layer->published());
  CHECK(facade.candidates().empty());
  REQUIRE_FALSE(registry.publish_layer(*layer));
  auto visible = facade.candidates();
  REQUIRE(visible.size() == 1);
  CHECK(visible.front().same_context_type(registry.find_type(runtime_type_of<both>())));
  REQUIRE_FALSE(registry.detach_layer(*layer));
  CHECK_FALSE(visible.front());
  CHECK(facade.candidates().empty());
}
#endif
