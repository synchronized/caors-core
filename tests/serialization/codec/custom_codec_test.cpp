// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "actor_plan_test_support.h"
#include "caors/serialization/error.h"
#include "serialization_custom_codec_test_support.h"

using namespace caors::tests::serialization;
TEST_CASE("serialization - custom codec specialization uses static capability", "[serialization]") {
  const caors::serialization::codec_capability codec =
      caors::serialization::codec_of<policy_custom_codec_value>();
  REQUIRE(codec);
  CHECK(codec.type() == caors::meta::id_of<policy_custom_codec_value>());
  CHECK(codec.can_write());
  CHECK(codec.can_read());
  CHECK(codec.can_make_value());

  const caors::serialization::codec_capability capability =
      caors::meta::resolve<policy_custom_codec_value>()
          .get_capability<caors::serialization::codec_capability>();
  REQUIRE(capability);
  CHECK(capability.type() == caors::meta::id_of<policy_custom_codec_value>());
  CHECK(capability.can_write());
  CHECK(capability.can_read());
  CHECK(capability.can_make_value());

  policy_custom_codec_value ref_source{6};
  const caors::serialization::codec_view ref_codec =
      capability.bind(caors::any_ref::from(ref_source));
  REQUIRE(ref_codec);
  CHECK(ref_codec.writable());

  const auto ref_value = ref_codec.make_value(caors::serialization::context{});
  REQUIRE(ref_value.succeeded());
  REQUIRE(ref_value->get_if<std::int64_t>() != nullptr);
  CHECK(*ref_value->get_if<std::int64_t>() == 106);

  caors::string ref_text;
  caors::serialization::text_writer ref_writer{ref_text};
  CHECK(ref_codec.write(caors::serialization::context{}, ref_writer).succeeded());
  CHECK(ref_text == "106");

  caors::any owned_source = caors::any::from(policy_custom_codec_value{5});
  const caors::serialization::codec_view owned_codec = capability.bind(owned_source.ref());
  REQUIRE(owned_codec);
  const auto capability_value = owned_codec.make_value(caors::serialization::context{});
  REQUIRE(capability_value.succeeded());
  REQUIRE(capability_value->get_if<std::int64_t>() != nullptr);
  CHECK(*capability_value->get_if<std::int64_t>() == 105);

  const policy_custom_codec_value readonly_source{8};
  const caors::serialization::codec_view readonly_codec =
      capability.bind(caors::any_ref::from(readonly_source));
  REQUIRE(readonly_codec);
  CHECK_FALSE(readonly_codec.writable());

  policy_custom_codec_value decoded_source{};
  const caors::serialization::codec_view decoded_codec =
      capability.bind(caors::any_ref::from(decoded_source));
  caors::serialization::json_reader decoded_reader{"109"};
  REQUIRE(decoded_codec.read(caors::serialization::context{}, decoded_reader).succeeded());
  CHECK(decoded_source.value == 9);

  caors::serialization::json_reader readonly_reader{"110"};
  CHECK_FALSE(readonly_codec.read(caors::serialization::context{}, readonly_reader).succeeded());

  int wrong_type = 0;
  CHECK_FALSE(capability.bind(caors::any_ref::from(wrong_type)));

  const caors::serialization::codec_view direct =
      caors::any_ref::from(ref_source).get_capability<caors::serialization::codec_capability>();
  REQUIRE(direct);
  CHECK(direct.make_value(caors::serialization::context{}).succeeded());

  CHECK_FALSE(caors::meta::find<policy_custom_codec_value>());
  CHECK(caors::serialization::find_codec(caors::meta::resolve<policy_custom_codec_value>()));

  REQUIRE(registration_result_ok(caors::registration::type_<policy_custom_codec_value>(
                                     "caors.test.serialization.policy_custom_codec_value")
                                     .commit()));
  CHECK(caors::serialization::find_codec(caors::meta::resolve<policy_custom_codec_value>()));
}

TEST_CASE("serialization - static codec handles erased values without registration",
          "[serialization]") {
  CHECK(caors::serialization::find_codec(caors::meta::resolve<static_codec_value>()));

  const static_codec_value value{9};
  const auto owned = caors::any::from(value);
  const auto codec = caors::serialization::codec_of<static_codec_value>();
  const auto erased = codec.bind(owned.ref()).make_value({});
  REQUIRE(erased.succeeded());
  REQUIRE(erased->get_if<std::int64_t>() != nullptr);
  CHECK(*erased->get_if<std::int64_t>() == 209);

  REQUIRE(registration_result_ok(
      caors::registration::type_<static_codec_value>("caors.test.serialization.static_codec_value")
          .commit()));
  CHECK(caors::serialization::find_codec(caors::meta::resolve<static_codec_value>()));
}

TEST_CASE("serialization - codec validates decode requirements before dispatch",
          "[serialization]") {
  const caors::serialization::codec_capability capability =
      caors::serialization::codec_of<borrowed_codec_value>();
  REQUIRE(capability);
  CHECK(capability.can_read());
  CHECK(capability.requirement() == caors::serialization::decode_requirement::borrowed_storage);

  borrowed_codec_value value{};
  const caors::serialization::codec_view view = capability.bind(caors::any_ref::from(value));
  REQUIRE(view);

  caors::serialization::context missing_storage_context;
  CHECK_FALSE(missing_storage_context.satisfies(
      caors::serialization::decode_requirement::borrowed_storage));
  caors::serialization::json_reader rejected_reader{"17"};
  const caors::error rejected = view.read(missing_storage_context, rejected_reader);
  CHECK(rejected == caors::error{caors::serialization::errc::unsupported});
  CHECK(value.value == 0);

  caors::serialization::string_storage storage;
  caors::serialization::context context;
  context.state.storage.string_view_storage = &storage;
  CHECK(context.satisfies(caors::serialization::decode_requirement::borrowed_storage));
  CHECK_FALSE(context.satisfies(caors::serialization::decode_requirement::caller_buffer));
  CHECK_FALSE(context.satisfies(caors::serialization::decode_requirement::object_graph));

  caors::serialization::json_reader accepted_reader{"17"};
  REQUIRE(view.read(context, accepted_reader).succeeded());
  CHECK(value.value == 17);
}

namespace {
using namespace caors;
namespace ser = caors::serialization;

template <int Offset> struct offset_codec {
  static constexpr bool nullable = false;
  static ser::data_schema schema() {
    return ser::data_schema::build(std::array<ser::schema_node, 1>{core::value_kind::int64})
        .value();
  }
  static error write(ser::writer& out, const policy_custom_codec_value& source) {
    return out.write_i64(static_cast<std::int64_t>(source.value) + Offset);
  }
  static error restore_into(ser::reader_node in, policy_custom_codec_value& target) {
    const auto* encoded = in.get_if<std::int64_t>();
    constexpr auto min = static_cast<std::int64_t>(std::numeric_limits<int>::min()) + Offset;
    constexpr auto max = static_cast<std::int64_t>(std::numeric_limits<int>::max()) + Offset;
    if (!encoded || *encoded < min || *encoded > max)
      return ser::errc::invalid_argument;
    target.value = static_cast<int>(*encoded - Offset);
    return {};
  }
};

constexpr auto record_id = guid::literal("bf3a36d5-6ff2-4c41-ae2d-a241721cd7cb");

void register_actor(meta::registry_builder& types) {
  REQUIRE_FALSE(types.type<policy_custom_codec_actor>(record_id)
                    .property<&policy_custom_codec_actor::value>("value")(ser::field{})
                    .metadata(ser::record{})
                    .commit());
}

template <int Offset> auto codec_record_plans() {
  meta::registry_builder types;
  register_actor(types);
  const auto id = guid::literal("e2aa8aaa-7778-4189-a6fd-cd9cc7206902");
  REQUIRE_FALSE(
      types.type<policy_custom_codec_value>(id)
          .capability(ser::cap::codec::of<policy_custom_codec_value, offset_codec<Offset>>())
          .commit());
  return record_plans<policy_custom_codec_actor>(types);
}

TEST_CASE("冻结记录中的自定义 Codec 由所属注册代决定", "[serialization][codec]") {
  auto [first, first_type] = codec_record_plans<100>();
  auto [second, second_type] = codec_record_plans<200>();
  auto a = first.find(first_type).value();
  auto b = second.find(second_type).value();
  policy_custom_codec_actor actor{{42}};
  CHECK(caors::to_json(a, actor).value() == R"({"value":142})");
  CHECK(caors::to_json(b, actor).value() == R"({"value":242})");
  REQUIRE(caors::read_json_from(a, actor, R"({"value":207})"));
  CHECK(actor.value.value == 107);
  REQUIRE(caors::read_json_from(b, actor, R"({"value":207})"));
  CHECK(actor.value.value == 7);
  const auto rejected = caors::read_json_from(b, actor, R"({"value":-9223372036854775808})");
  REQUIRE_FALSE(rejected);
  CHECK(rejected.error().cause == ser::errc::invalid_argument);
  CHECK(rejected.error().path == vector<string>{"value"});
  CHECK(actor.value.value == 7);

  // 该类型同时具有兼容后端的静态 Codec。独立注册代仍须自行登记持久化策略。
  meta::registry_builder types;
  register_actor(types);
  auto registry = types.build().value();
  ser::plan_set_builder builder{registry};
  REQUIRE_FALSE(builder.add_root<policy_custom_codec_actor>(ser::plan_operation::capture));
  const auto missing = builder.build();
  REQUIRE_FALSE(missing);
  CHECK(missing.error().cause == ser::errc::unsupported);
  CHECK(missing.error().path == vector<string>{"value"});
}
} // namespace
