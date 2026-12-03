// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：serialization_polymorphic_value_factory_polymorphic_value_factory_roundtrips_unique_pointer_test.cpp

#include "actor_plan_test_support.h"
#include "legacy_field_test_support.h"
#include "serialization_polymorphic_value_factory_test_support.h"

#include <cstdint>

using namespace caors::tests::serialization;
using namespace caors::tests::serialization::polymorphic_value_factory;

namespace {

class envelope_reader final : public caors::serialization::field_reader {
public:
  explicit envelope_reader(const caors::core::value& value) noexcept : reader_(value) {}

  [[nodiscard]] caors::serialization::format_features features() const noexcept override {
    return reader_.features();
  }

  [[nodiscard]] caors::error begin_object(std::size_t field_count_hint) override {
    return reader_.begin_object(field_count_hint);
  }

  [[nodiscard]] caors::error begin_field(const caors::serialization::field_schema& field) override {
    return reader_.begin_field(field);
  }

  [[nodiscard]] caors::error begin_array(std::size_t& size) override {
    return reader_.begin_array(size);
  }

  [[nodiscard]] caors::error begin_element(std::size_t index) override {
    return reader_.begin_element(index);
  }

  [[nodiscard]] caors::error begin_dictionary(std::size_t& size) override {
    return reader_.begin_dictionary(size);
  }

  [[nodiscard]] caors::error begin_entry(std::size_t index) override {
    return reader_.begin_entry(index);
  }

  [[nodiscard]] caors::error begin_key() override { return reader_.begin_key(); }
  [[nodiscard]] caors::error end_key() override { return reader_.end_key(); }
  [[nodiscard]] caors::error begin_value() override { return reader_.begin_value(); }
  [[nodiscard]] caors::error end_value() override { return reader_.end_value(); }
  [[nodiscard]] caors::error end_entry() override { return reader_.end_entry(); }
  [[nodiscard]] caors::error end_dictionary() override { return reader_.end_dictionary(); }

  [[nodiscard]] caors::error read_bool(bool& value) override { return reader_.read_bool(value); }
  [[nodiscard]] caors::error read_i64(std::int64_t& value) override {
    return reader_.read_i64(value);
  }
  [[nodiscard]] caors::error read_u64(std::uint64_t& value) override {
    return reader_.read_u64(value);
  }
  [[nodiscard]] caors::error read_f64(double& value) override { return reader_.read_f64(value); }
  [[nodiscard]] caors::error read_string(caors::string& value) override {
    return reader_.read_string(value);
  }

  [[nodiscard]] bool is_null() const noexcept override { return reader_.is_null(); }

  [[nodiscard]] bool
  is_polymorphic_envelope(const caors::serialization::context& context) const noexcept override {
    return reader_.is_polymorphic_envelope(context);
  }

  [[nodiscard]] caors::error
  read_polymorphic_type_guid(const caors::serialization::context& context,
                             caors::type_guid& value) override {
    return reader_.read_polymorphic_type_guid(context, value);
  }

  [[nodiscard]] caors::error
  begin_polymorphic_value(const caors::serialization::context& context) override {
    return reader_.begin_polymorphic_value(context);
  }

  [[nodiscard]] caors::error end_polymorphic_value() override {
    return reader_.end_polymorphic_value();
  }

  [[nodiscard]] caors::error end_element() override { return reader_.end_element(); }
  [[nodiscard]] caors::error end_array() override { return reader_.end_array(); }
  [[nodiscard]] caors::error end_field() override { return reader_.end_field(); }
  [[nodiscard]] caors::error end_object() override { return reader_.end_object(); }

private:
  caors::serialization::field_value_reader reader_;
};

} // namespace

TEST_CASE("serialization - polymorphic value factory reads envelope through reader hooks",
          "[serialization]") {
  require_polymorphic_factory_metadata();

  polymorphic_factory_unique_holder holder{};
  caors::memory::unique_ptr<polymorphic_factory_actor> owner{new polymorphic_factory_player(1)};
  auto* player = static_cast<polymorphic_factory_player*>(owner.get());
  player->level = 44;
  player->name = "Via";
  holder.owner = std::move(owner);

  caors::serialization::json_field_writer writer;
  REQUIRE(write_legacy_fields({}, holder, writer).succeeded());
  const auto value = caors::serialization::parse_json(writer.text());
  REQUIRE(value.succeeded());

  envelope_reader reader{value.value()};
  caors::tracking_resource tracking{&caors::get_system_memory_resource()};
  caors::serialization::context context;
  context.resolvers.memory.result_resource = &tracking;
  polymorphic_factory_unique_holder decoded{};
  const caors::error status = read_legacy_fields(context, decoded, reader);
  REQUIRE(status.succeeded());

  auto* decoded_owner = dynamic_cast<polymorphic_factory_player*>(decoded.owner.get());
  REQUIRE(decoded_owner != nullptr);
  CHECK(decoded_owner->level == 44);
  CHECK(decoded_owner->name == "Via");
  CHECK(tracking.statistics().bytes_in_use >= sizeof(polymorphic_factory_player));
  decoded.owner.reset();
  CHECK(tracking.statistics().bytes_in_use == 0);
}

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
        ser::schema_optional{1},
        ser::schema_tagged{{{core::global_tag{factory_player_guid.value}, 2}}},
        ser::schema_record{factory_player_guid.value, 1, {{"level", 3, true}, {"name", 4, true}}},
        core::value_kind::int64, core::value_kind::string};
    return ser::data_schema::build(nodes).value();
  }

  static error write(ser::writer& out, const Owner& owner) {
    if (!owner)
      return out.write_null();
    const auto* actual = dynamic_cast<const player*>(owner.get());
    if (!actual)
      return ser::errc::invalid_type;
    if (auto e = out.begin_tagged(core::global_tag{factory_player_guid.value}))
      return e;
    if (auto e = out.begin_record(factory_player_guid.value, 2))
      return e;
    if (auto e = out.field("level"))
      return e;
    if (auto e = out.write_i64(actual->level))
      return e;
    if (auto e = out.field("name"))
      return e;
    if (auto e = out.write_string(actual->name))
      return e;
    if (auto e = out.end_record())
      return e;
    return out.end_tagged();
  }

  static result<Owner> construct(ser::reader_node) {
    return caors::unexpected{error{ser::errc::unsupported}};
  }

  static result<Owner> construct(ser::reader_node input, memory_resource* resource) {
    if (input.kind() == core::value_kind::null)
      return Owner{};
    if (input.tag() != core::value_tag{core::global_tag{factory_player_guid.value}})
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
  static Owner create(int level, memory_resource* resource) {
    auto* r = resource ? resource : get_default_memory_resource();
    if constexpr (std::same_as<Owner, shared_actor>) {
      return std::allocate_shared<player>(caors::allocator<player>{r}, level, r);
    } else {
      const auto destroy = [](void* state, void* object) noexcept {
        memory::destroy(static_cast<player*>(object), static_cast<memory_resource*>(state));
      };
      return unique_actor{memory::make<player>(r, level, r),
                          memory::erased_deleter<actor>{r, destroy}};
    }
  }
};

template <class Holder, auto Member> void check_player_factory(guid holder_id, guid pointer_id) {
  using pointer = std::remove_cvref_t<decltype(std::declval<Holder&>().*Member)>;
  meta::registry_builder types;
  REQUIRE_FALSE(types.type<pointer>(pointer_id)
                    .capability(ser::cap::codec::of<pointer, player_codec<pointer>>())
                    .commit());
  REQUIRE_FALSE(types.type<Holder>(holder_id)
                    .template property<Member>("actor")
                    .metadata(ser::record{ser::record_policy::all})
                    .commit());
  auto [plans, type] = record_plans<Holder>(types);
  const auto plan = plans.find(type).value();
  tracking_resource tracking{&get_system_memory_resource()};
  ser::execution_options options{.result_resource = &tracking};
  Holder source, target;
  auto& original = source.*Member;
  auto& installed = target.*Member;
  original = player_codec<pointer>::create(43, nullptr);
  auto& native = static_cast<player&>(*original);
  constexpr std::string_view player_name = "Una the keeper of the northern lighthouse";
  native.name = player_name;
  const auto json = caors::to_json(plan, source);
  REQUIRE(json);
  REQUIRE(caors::read_json_from(plan, target, *json, options));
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
  CHECK(status.error().path == vector<string>{"actor"});
  CHECK(installed.get() == accepted);
  CHECK(accepted->name == player_name);
  CHECK(tracking.statistics().allocation_count > before.allocation_count);
  CHECK(tracking.statistics().bytes_in_use == before.bytes_in_use);
  REQUIRE(caors::read_json_from(plan, target, R"({"actor":null})", options));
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
