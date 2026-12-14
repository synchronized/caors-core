// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：serialization_polymorphic_value_factory_polymorphic_value_factory_roundtrips_unique_pointer_test.cpp

#include "actor_plan_test_support.h"
#include "caors/serialization/json.h"
#include "serialization_polymorphic_value_factory_test_support.h"

#include <cstdint>

using namespace caors::tests::serialization;
using namespace caors::tests::serialization::polymorphic_value_factory;

namespace {
using namespace caors;
namespace ser = caors::serialization;
using actor = polymorphic_factory_actor;
using player = polymorphic_factory_player;
using unique_actor = memory::unique_ptr<actor>;
using shared_actor = std::shared_ptr<actor>;

template <class Owner> struct player_codec {
  static ser::data_schema schema() {
    const std::array<ser::schema_node, 5> nodes{
        ser::schema_optional{1}, ser::schema_tagged{{{caors::global_tag{factory_player_guid}, 2}}},
        ser::schema_record{factory_player_guid, 1, {{"level", 3, true}, {"name", 4, true}}},
        caors::value_kind::int64, caors::value_kind::string};
    return ser::data_schema::build(nodes).value();
  }

  static error write(ser::writer& out, const Owner& owner) {
    if (!owner)
      return out.write_null();
    const auto* actual = dynamic_cast<const player*>(owner.get());
    if (!actual)
      return ser::errc::invalid_type;
    if (auto e = out.begin_tagged(caors::global_tag{factory_player_guid}); e.failed())
      return e;
    if (auto e = out.begin_record(factory_player_guid, 2); e.failed())
      return e;
    if (auto e = out.field("level"); e.failed())
      return e;
    if (auto e = out.write_i64(actual->level); e.failed())
      return e;
    if (auto e = out.field("name"); e.failed())
      return e;
    if (auto e = out.write_string(actual->name); e.failed())
      return e;
    if (auto e = out.end_record(); e.failed())
      return e;
    return out.end_tagged();
  }

  static result<Owner> construct(ser::reader_node) {
    return caors::unexpected{error{ser::errc::unsupported}};
  }

  static result<Owner> construct(ser::reader_node input, caors::memory::memory_resource* resource) {
    if (input.kind() == caors::value_kind::null)
      return Owner{};
    if (input.tag() != caors::value_tag{caors::global_tag{factory_player_guid}})
      return caors::unexpected{error{ser::errc::invalid_type}};
    auto payload = input.content();
    if (!payload)
      return caors::unexpected{error{ser::errc::invalid_field}};
    auto level = payload->find("level");
    auto name = payload->find("name");
    const auto* number = level ? level->get_if<std::int64_t>() : nullptr;
    if (!number || !std::in_range<int>(*number) || !name || !name->string())
      return caors::unexpected{error{ser::errc::invalid_field}};

    auto candidate = create(static_cast<int>(*number), resource);
    if (!static_cast<player&>(*candidate).set_name(*name->string()))
      return caors::unexpected{error{ser::errc::invalid_argument}};
    return candidate;
  }
  static Owner create(int level, caors::memory::memory_resource* resource) {
    auto* r = resource ? resource : &caors::memory::default_resource();
    if constexpr (std::same_as<Owner, shared_actor>) {
      return std::allocate_shared<player>(caors::memory::allocator<player>{r}, level, r);
    } else {
      const auto destroy = [](void* state, void* object) noexcept {
        memory::destroy(static_cast<player*>(object),
                        static_cast<caors::memory::memory_resource*>(state));
      };
      return unique_actor{memory::make<player>(r, level, r),
                          memory::erased_deleter<actor>{r, destroy}};
    }
  }
};

template <class Holder, auto Member> void check_player_factory(guid holder_id, guid pointer_id) {
  using pointer = std::remove_cvref_t<decltype(std::declval<Holder&>().*Member)>;
  meta::registry_builder types;
  REQUIRE(types.type<pointer>(pointer_id)
                    .capability(ser::cap::codec::of<pointer, player_codec<pointer>>())
                    .commit().ok());
  REQUIRE(types.type<Holder>(holder_id)
                    .template property<Member>("actor")
                    .metadata(ser::record{ser::record_policy::all})
                    .commit().ok());
  auto [plans, type] = record_plans<Holder>(types);
  const auto plan = plans.find(type).value();
  tracking_resource tracking{&caors::memory::default_resource()};
  ser::execution_options options{.result_resource = &tracking};
  Holder source, target;
  auto& original = source.*Member;
  auto& installed = target.*Member;
  original = player_codec<pointer>::create(43, nullptr);
  auto& native = static_cast<player&>(*original);
  constexpr std::string_view player_name = "Una the keeper of the northern lighthouse";
  native.name = player_name;
  const auto json = caors::serialization::json::encode(plan, source);
  REQUIRE(json);
  REQUIRE(caors::serialization::json::restore_into(plan, target, *json, options));
  auto* accepted = dynamic_cast<player*>(installed.get());
  REQUIRE(accepted);
  CHECK(accepted->name == player_name);
  CHECK(accepted->level == 43);
  CHECK(accepted->name.get_allocator().resource() == &tracking);
  const auto before = tracking.statistics();
  CHECK(before.bytes_in_use >= sizeof(player));
  native.name.clear();
  const auto rejected = plan.capture(meta::make_any_ref(type, source));
  REQUIRE(rejected);
  const auto status = plan.restore_into(meta::make_any_ref(type, target), *rejected, options);
  REQUIRE_FALSE(status);
  CHECK(status.error().cause == ser::errc::invalid_argument);
  CHECK(status.error().path == caors::containers::vector<caors::containers::string>{"actor"});
  CHECK(installed.get() == accepted);
  CHECK(accepted->name == player_name);
  CHECK(tracking.statistics().allocation_count > before.allocation_count);
  CHECK(tracking.statistics().bytes_in_use == before.bytes_in_use);
  REQUIRE(caors::serialization::json::restore_into(plan, target, R"({"actor":null})", options));
  CHECK_FALSE(installed);
  CHECK(tracking.statistics().bytes_in_use == 0);
  CHECK(tracking.statistics().allocation_count == tracking.statistics().deallocation_count);
}
} // namespace

TEST_CASE("显式多态工厂在结果资源上构造非默认派生对象，失败时保留原指针",
          "[serialization][plan-io]") {
  check_player_factory<polymorphic_factory_unique_holder,
                       &polymorphic_factory_unique_holder::owner>(
      caors::guid::literal("623a9281-bcbf-4552-9058-467b34a33c87"),
      caors::guid::literal("84fb3546-097f-4f8b-8a73-f735926eb81a"));
  check_player_factory<polymorphic_factory_holder, &polymorphic_factory_holder::shared>(
      caors::guid::literal("87882b53-0be0-41a8-9591-d328b347f213"),
      caors::guid::literal("476243bb-9067-411f-a9b1-fc23cb68cebf"));
}
