// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：serialization_container_resource_test.cpp

#include "actor_plan_test_support.h"
#include "caors/containers/string.h"
#include "caors/containers/unordered_map.h"
#include "caors/containers/vector.h"
#include "caors/memory.h"
#include "caors/serialization/json.h"
#include "serialization_test_support.h"

using namespace caors::tests::serialization;

namespace {

struct resource_propagation_holder {
  using allocator_type = caors::memory::allocator<resource_propagation_holder>;

  resource_propagation_holder() = default;

  explicit resource_propagation_holder(const allocator_type& allocator)
      : names(caors::memory::allocator<caors::containers::string>{allocator.resource()}),
        groups(caors::memory::allocator<caors::containers::vector<int>>{allocator.resource()}),
        labels(typename caors::containers::unordered_map<caors::containers::string,
                                                         caors::containers::string>::allocator_type{
            allocator.resource()}) {}

  caors::containers::vector<caors::containers::string> names{};
  caors::containers::vector<caors::containers::vector<int>> groups{};
  caors::containers::unordered_map<caors::containers::string, caors::containers::string> labels{};
  std::optional<caors::containers::string> maybe{};
  std::variant<int, caors::containers::string, caors::containers::vector<int>> choice{0};
};

auto resource_plans() {
  namespace ser = caors::serialization;
  using holder = resource_propagation_holder;
  caors::meta::registry_builder types;
  REQUIRE_FALSE(types
                    .type<decltype(holder::choice)>(
                        caors::guid::literal("a2a1e4cf-717a-426e-be93-e323c28db757"))
                    .metadata(ser::variant_schema{
                        caors::guid::literal("acd8e9e5-d432-4c82-96a5-fa63e60b67ef"), {10, 20, 30}})
                    .commit());
  REQUIRE_FALSE(types.type<holder>(caors::guid::literal("6636185b-9365-41dc-a4e1-52be21ca2266"))
                    .property<&holder::names>("names")
                    .property<&holder::groups>("groups")
                    .property<&holder::labels>("labels")
                    .property<&holder::maybe>("maybe")
                    .property<&holder::choice>("choice")
                    .metadata(ser::record{ser::record_policy::all})
                    .commit());
  return record_plans<holder>(types);
}

} // namespace

TEST_CASE("冻结计划将结果资源传入容器、可选值和分支载荷", "[serialization][memory]") {
  auto [plans, type] = resource_plans();
  const auto plan = plans.find(type).value();
  resource_propagation_holder source;
  source.names = {"Ada", "Grace"};
  source.groups = {{1, 2}, {3}};
  source.labels.emplace("role", "engineer");
  source.maybe.emplace("present");
  source.choice.emplace<caors::containers::string>("variant");
  auto json = caors::serialization::json::encode(plan, source);
  REQUIRE(json);
  caors::tracking_resource tracking(&caors::memory::default_resource());

  struct holder_deleter {
    caors::memory::memory_resource* resource = nullptr;

    void operator()(resource_propagation_holder* value) const noexcept {
      caors::destroy(value, resource);
    }
  };

  std::unique_ptr<resource_propagation_holder, holder_deleter> decoded{
      caors::make<resource_propagation_holder>(&tracking),
      holder_deleter{&tracking},
  };
  REQUIRE(decoded != nullptr);

  const auto result = caors::serialization::json::restore_into(plan, *decoded, *json,
                                                               {.result_resource = &tracking});
  REQUIRE(result.succeeded());

  CHECK(decoded->names.get_allocator().resource() == &tracking);
  REQUIRE(decoded->names.size() == 2);
  CHECK(decoded->names[0] == "Ada");
  CHECK(decoded->names[0].get_allocator().resource() == &tracking);
  CHECK(decoded->names[1].get_allocator().resource() == &tracking);

  CHECK(decoded->groups.get_allocator().resource() == &tracking);
  REQUIRE(decoded->groups.size() == 2);
  REQUIRE(decoded->groups[0].size() == 2);
  CHECK(decoded->groups[0].get_allocator().resource() == &tracking);
  CHECK(decoded->groups[0][0] == 1);
  CHECK(decoded->groups[0][1] == 2);
  CHECK(decoded->groups[1].get_allocator().resource() == &tracking);
  CHECK(decoded->groups[1][0] == 3);

  CHECK(decoded->labels.get_allocator().resource() == &tracking);
  {
    caors::containers::string role_key{caors::memory::allocator<char>{&tracking}};
    role_key = "role";
    const auto label = decoded->labels.find(role_key);
    REQUIRE(label != decoded->labels.end());
    CHECK(label->first.get_allocator().resource() == &tracking);
    CHECK(label->second == "engineer");
    CHECK(label->second.get_allocator().resource() == &tracking);
  }

  REQUIRE(decoded->maybe.has_value());
  CHECK(*decoded->maybe == "present");
  CHECK(decoded->maybe->get_allocator().resource() == &tracking);

  REQUIRE(std::holds_alternative<caors::containers::string>(decoded->choice));
  CHECK(std::get<caors::containers::string>(decoded->choice) == "variant");
  CHECK(std::get<caors::containers::string>(decoded->choice).get_allocator().resource() ==
        &tracking);

  decoded.reset();
  const caors::memory_statistics statistics = tracking.statistics();
  CHECK(statistics.bytes_in_use == 0);
  CHECK(statistics.allocation_count == statistics.deallocation_count);
}
