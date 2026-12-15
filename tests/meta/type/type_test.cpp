// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：meta_type_basic_meta_type_built_in_c_types_have_default_names_test.cpp

#include "caors/identity/compiler_type_name.h"
#include "caors/meta/cap/enumeration.h"
#include "caors/meta/error.h"
#include "caors/meta/registry_builder.h"
#include "meta_type_basic_test_support.h"

#include <array>
#include <tuple>
#include <vector>

using namespace caors::tests::meta_type_basic;

namespace {
struct named_type {};
struct identified_type {};
struct budget_type {
  int field = 0;
};
constexpr auto declared_guid = caors::guid::literal("fc367773-91e1-489a-8121-35d3c077a45c");
} // namespace

template <> struct caors::type_declaration_traits<budget_type> {
  static constexpr caors::type_declaration value{.name = "test.budget.type"};
};

TEST_CASE("原生类型首次解析和插件注册遇到额度后可恢复", "[meta]") {
  using namespace caors;
  meta::registry_builder plugin;
  const auto used = string_name::statistics();
  struct restore_limits {
    caors::name_limits limits;
    ~restore_limits() { (void)string_name::set_limits(limits); }
  } reset{used.limits};
  REQUIRE(string_name::set_limits({used.entries, used.text_bytes}).ok());
  auto native = meta::resolve<budget_type>();
  REQUIRE(native.valid());
  CHECK(native.name().empty());
  CHECK(plugin.type<budget_type>().commit().code() == std::errc::no_buffer_space);
  CHECK(plugin.extend<budget_type>().commit().code() == std::errc::no_buffer_space);
  REQUIRE(string_name::set_limits(used.limits).ok());
  CHECK(native.name() == "test.budget.type");

  auto type = plugin.type<budget_type>();
  const auto after = string_name::statistics();
  REQUIRE(string_name::set_limits({after.entries, after.text_bytes}).ok());
  CHECK(type.property<&budget_type::field>("test.budget.field").commit().code() ==
        std::errc::no_buffer_space);
  REQUIRE(string_name::set_limits(used.limits).ok());
  REQUIRE(
      plugin.type<budget_type>().property<&budget_type::field>("test.budget.field").commit().ok());
  REQUIRE(plugin.build());
}

template <> struct caors::type_declaration_traits<named_type> {
  static constexpr caors::type_declaration value{.name = "test.named"};
};

template <> struct caors::type_declaration_traits<identified_type> {
  static constexpr caors::type_declaration value{.stable_id = caors::stable_type_id{declared_guid}};
};

TEST_CASE("无声明名称时，登记与扩展使用归一化类型的编译器名称", "[meta]") {
  using namespace caors;
  meta::registry_builder builder;
  SECTION("登记类型") {
    REQUIRE(builder.type<identified_type>(caors::stable_type_id{declared_guid}).commit().ok());
  }
  SECTION("仅登记带 cv/ref 的扩展") {
    REQUIRE(builder.extend<const identified_type&>().metadata(7).commit().ok());
  }
  const auto registry = builder.build();
  REQUIRE(registry);
  const auto registered = registry.value().resolve(type_id_of<identified_type>());
  REQUIRE(registered.valid());
  CHECK(registered.name().view() == caors::compiler_type_name<identified_type>());
}

TEST_CASE("名称和 GUID 可独立声明，注册代可补充另一项", "[meta]") {
  using namespace caors;
  static_assert(caors::declared_type_name<const named_type&>() == "test.named");
  static_assert(!caors::declared_stable_type_id<named_type>());
  static_assert(caors::declared_type_name<identified_type>().empty());
  static_assert(caors::declared_stable_type_id<volatile identified_type&&>().value() ==
                declared_guid);
  static_assert(!caors::declared_stable_type_id<identified_type*>());
  static_assert(caors::declared_type_name<std::vector<int>>().empty());
  CHECK(meta::resolve<std::vector<int>>().name() == "std.vector<i32>");

  constexpr auto assigned = guid::literal("eae8e622-d495-469a-80b2-30ad0542c43e");
  meta::registry_builder builder;
  CHECK(builder.type<named_type>(caors::stable_type_id{assigned}, "wrong.name").commit() ==
        meta::registration_errc::inconsistent_type);
  REQUIRE(builder.type<named_type>(caors::stable_type_id{assigned}).commit().ok());
  REQUIRE(builder.type<identified_type>("test.identified").commit().ok());
  const auto registry = builder.build().value();
  REQUIRE(registry.resolve(caors::stable_type_id{assigned}).valid());
  CHECK(registry.resolve(caors::stable_type_id{assigned})
            .same_context_type(registry.resolve("test.named")));
  REQUIRE(registry.resolve("test.identified").valid());
  CHECK(registry.resolve("test.identified").stable_id().value() == declared_guid);
}

TEST_CASE("两个注册代可以为同一容器指定各自的名称", "[meta]") {
  using namespace caors;
  using scores = std::vector<int>;
  meta::registry_builder game, editor;
  REQUIRE(game.extend<scores>().metadata(7).commit().ok());
  REQUIRE(game.type<scores>("game.scores").commit().ok());
  REQUIRE(editor.type<scores>("editor.scores").commit().ok());

  const auto game_registry = game.build().value();
  const auto editor_registry = editor.build().value();
  const auto game_type = game_registry.resolve<scores>();
  const auto editor_type = editor_registry.resolve(game_type);
  REQUIRE(game_type.name() == "game.scores");
  REQUIRE(editor_type.name() == "editor.scores");
  CHECK(game_registry.resolve("game.scores").same_context_type(game_type));
  CHECK(editor_registry.resolve("editor.scores").same_context_type(editor_type));
  CHECK_FALSE(game_registry.resolve("editor.scores"));
  CHECK_FALSE(editor_registry.resolve("game.scores"));
  CHECK_FALSE(game_registry.resolve("std.vector<i32>"));
  REQUIRE(game_type.metadata().find<int>());
  CHECK(*game_type.metadata().find<int>() == 7);
  CHECK_FALSE(editor_type.metadata().find<int>());
  CHECK(meta::resolve<scores>().name() == "std.vector<i32>");
}

TEST_CASE("登记已驻留的别名不占用原生组合名额度", "[meta]") {
  using namespace caors;
  using samples = std::array<int, 271>;
  constexpr auto native_name = "std.array<i32,271>";
  constexpr auto alias = "test.samples.271";
  meta::registry_builder builder;
  REQUIRE(string_name::try_intern(alias));
  REQUIRE_FALSE(string_name::find(native_name));
  const auto used = string_name::statistics();
  {
    struct reset_limits {
      caors::name_limits limits;
      ~reset_limits() { (void)string_name::set_limits(limits); }
    } reset{used.limits};
    REQUIRE(string_name::set_limits({used.entries, used.text_bytes}).ok());
    REQUIRE(builder.type<samples>(alias).commit().ok());
    CHECK(meta::resolve<samples>().name().empty());
    CHECK_FALSE(string_name::find(native_name));
  }
  const auto registry = builder.build().value();
  CHECK(registry.resolve<samples>().name() == alias);
  CHECK(meta::resolve<samples>().name() == native_name);
}

TEST_CASE("省略注册名时沿用组合名称", "[meta]") {
  using namespace caors;
  using scores = std::vector<int>;
  meta::registry_builder builder;
  SECTION("正式登记") { REQUIRE(builder.type<scores>().commit().ok()); }
  SECTION("仅登记扩展") { REQUIRE(builder.extend<scores>().metadata(7).commit().ok()); }
  const auto registry = builder.build().value();
  CHECK(registry.resolve("std.vector<i32>").same_context_type(registry.resolve<scores>()));
}

TEST_CASE("组合名称保留空参数列表、零容量和未知元素的语义", "[meta]") {
  using namespace caors;
  CHECK(meta::resolve<std::tuple<>>().name() == "std.tuple<>");
  CHECK(meta::resolve<std::array<std::vector<int>, 0>>().name() == "std.array<std.vector<i32>,0>");
  CHECK(meta::resolve<std::tuple<int, identified_type>>().name().empty());
}

TEST_CASE("meta type - built-in C++ types have default names", "[meta]") {
  CHECK(caors::declared_type_name<int>() == "i32");
  CHECK(caors::declared_type_name<float>() == "f32");
  CHECK(caors::declared_type_name<bool>() == "bool");
}

TEST_CASE("内置类型按名称和持久身份定位同一登记记录", "[meta][scalar]") {
  using namespace caors;
  meta::registry_builder builder;
  auto declare = [&]<typename T>() {
    REQUIRE(builder.type<T>().commit().ok());
  };
  auto each = []<typename F>(F apply) {
    apply.template operator()<bool>();
    apply.template operator()<std::int8_t>();
    apply.template operator()<std::uint8_t>();
    apply.template operator()<std::int16_t>();
    apply.template operator()<std::uint16_t>();
    apply.template operator()<std::int32_t>();
    apply.template operator()<std::uint32_t>();
    apply.template operator()<std::int64_t>();
    apply.template operator()<std::uint64_t>();
    apply.template operator()<float>();
    apply.template operator()<double>();
    apply.template operator()<std::string>();
    apply.template operator()<caors::string>();
    apply.template operator()<std::string_view>();
    apply.template operator()<std::filesystem::path>();
    apply.template operator()<std::chrono::nanoseconds>();
    apply.template operator()<std::chrono::microseconds>();
    apply.template operator()<std::chrono::milliseconds>();
    apply.template operator()<std::chrono::seconds>();
    apply.template operator()<std::chrono::minutes>();
    apply.template operator()<std::chrono::hours>();
    apply.template operator()<std::chrono::system_clock::time_point>();
    apply.template operator()<caors::guid>();
    apply.template operator()<caors::stable_type_id>();
    apply.template operator()<caors::string_name>();
  };
  each(declare);
  REQUIRE(builder.type<char>().commit().ok());
  const auto owner = builder.build().value();
  each([&]<typename T>() {
    constexpr auto declared = declared_type<T>();
    const auto value = owner.resolve<T>();
    REQUIRE(value);
    CHECK(value.name().view() == declared.name);
    CHECK(value.stable_id() == declared.stable_id);
    CHECK(owner.resolve(declared.name).same_context_type(value));
    CHECK(owner.resolve(declared.stable_id).same_context_type(value));
  });
  CHECK_FALSE(owner.resolve<char>().stable_id());
  CHECK(owner.resolve<char>().name() == "char");
  CHECK_FALSE(owner.resolve<char>().same_context_type(owner.resolve<std::int8_t>()));
  meta::registry_builder conflict;
  CHECK(conflict.type<std::int32_t>("int").commit() == meta::registration_errc::inconsistent_type);
  CHECK(conflict.type<std::string>(declared_stable_type_id<caors::string>()).commit() ==
        meta::registration_errc::inconsistent_type);
  CHECK(conflict.type<float>(declared_stable_type_id<double>()).commit() ==
        meta::registration_errc::inconsistent_type);
}

TEST_CASE("meta type - declared identity is preserved by registration", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::meta::type fallback = caors::meta::resolve<declared_identity_type>();
  REQUIRE(fallback);
  CHECK_FALSE(caors::meta::detail::type_access::registered_record_of(fallback));
  CHECK(fallback.name() == caors::string_name{"caors.test.type.declared_identity"});
  CHECK(fallback.stable_id().value() == declared_identity_guid);

  const caors::error conflict =
      test_registry_builder.type<declared_identity_type>("caors.test.type.wrong_identity").commit();
  REQUIRE(conflict.failed());
  CHECK(conflict == caors::meta::registration_errc::inconsistent_type);
  constexpr auto conflicting_guid =
      caors::guid::from_bytes({0xFF, 0xEE, 0xDD, 0xCC, 0xBB, 0xAA, 0x99, 0x88, 0x77, 0x66, 0x55,
                               0x44, 0x33, 0x22, 0x11, 0x00});
  const caors::error guid_conflict =
      test_registry_builder
          .type<declared_identity_type>(caors::stable_type_id{conflicting_guid},
                                        "caors.test.type.declared_identity")
          .commit();
  REQUIRE(guid_conflict.failed());
  CHECK(guid_conflict == caors::meta::registration_errc::inconsistent_type);
  CHECK(test_registry_builder.type<declared_identity_type>().validate().ok());

  REQUIRE(test_registry_builder.type<declared_identity_type>("caors.test.type.declared_identity")
              .commit() == caors::error{});

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type registered = test_registry.find_type<declared_identity_type>();
  REQUIRE(registered);
  CHECK(registered.name() == fallback.name());
  CHECK(registered.stable_id().value() == fallback.stable_id().value());
  const auto native = caors::meta::resolve<declared_identity_type>();
  CHECK_FALSE(caors::meta::detail::type_access::registered_record_of(native));
  CHECK(native.same_context_type(fallback));
  CHECK_FALSE(native.same_context_type(registered));
}

// 原测试文件：meta_type_basic_meta_type_type_id_is_allocated_by_explicit_registration_test.cpp

#include "meta_type_basic_test_support.h"

using namespace caors::tests::meta_type_basic;
TEST_CASE("meta type - static type id is available before explicit registration", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  caors::meta::registry_builder builder;
  const caors::meta::type static_type = caors::meta::resolve<anonymous_cpp_type>();
  REQUIRE(static_type);
  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  CHECK_FALSE(test_registry.find_type<anonymous_cpp_type>());
  CHECK(caors::type_id_of<anonymous_cpp_type>() == static_type.id());
  const caors::any static_value = caors::meta::make_any(static_type);
  REQUIRE(static_value.valid());
  CHECK(static_value.size() == sizeof(anonymous_cpp_type));
  CHECK(static_value.alignment() == alignof(anonymous_cpp_type));

  REQUIRE(builder.type<anonymous_cpp_type>("caors.test.type.anonymous_cpp").commit().ok());
  const auto registry = builder.build().value();
  CHECK_FALSE(registry.resolve("caors.test.type.unregistered_name").id());

  const caors::type_id first = caors::type_id_of<anonymous_cpp_type>();
  const caors::type_id second = caors::type_id_of<anonymous_cpp_type>();

  CHECK(first);
  CHECK(first == second);
  CHECK(first == static_type.id());

  auto named = registry.resolve("caors.test.type.anonymous_cpp");
  REQUIRE(named);
  CHECK(named.valid());
  CHECK(named.id() == first);
  CHECK(registry.resolve<anonymous_cpp_type>().id() == first);
  CHECK(caors::meta::make_any(registry.resolve(first)).valid());
  anonymous_cpp_type object;
  CHECK(registry.owns(caors::meta::make_any_ref(named, object).to_any().get_type()));
}

// 原测试文件：meta_type_basic_meta_type_view_describes_layout_test.cpp

#include "meta_type_basic_test_support.h"

using namespace caors::tests::meta_type_basic;
TEST_CASE("meta type view - describes layout", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  constexpr std::string_view name = "caors.test.sample";
  REQUIRE(test_registry_builder.type<sample_type>(name).commit() == caors::error{});
  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type type = test_registry.find_type<sample_type>();

  CHECK(type.valid());
  CHECK(type.id());
  CHECK(type.name() == name);
  CHECK_FALSE(type.stable_id().value());
  const caors::any type_value = caors::meta::make_any(type);
  REQUIRE(type_value.valid());
  CHECK(type_value.size() == sizeof(sample_type));
  CHECK(type_value.alignment() == alignof(sample_type));
  CHECK(type.bases().empty());
  CHECK(type.valid());

  caors::any value = caors::meta::make_any(type);
  REQUIRE(value.valid());
  REQUIRE(value.try_cast<sample_type>() != nullptr);
  CHECK(value.try_set(sample_type{7}));
  REQUIRE(value.try_cast<const sample_type>() != nullptr);
  CHECK(value.try_cast<const sample_type>()->value == 7);
}

// 原测试文件：meta_type_basic_meta_type_view_describes_stable_type_guid_test.cpp

#include "meta_type_basic_test_support.h"

using namespace caors::tests::meta_type_basic;
TEST_CASE("meta type view - describes stable type guid", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  const auto guid = caors::guid::parse("5ed39a97-7b20-4d87-86ac-e62a4a615b10");
  REQUIRE(guid.has_value());

  REQUIRE(test_registry_builder
              .type<guid_sample_type>(caors::stable_type_id{*guid}, "caors.test.guid.sample")
              .commit() == caors::error{});
  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type type = test_registry.find_type<guid_sample_type>();
  static_assert(std::same_as<decltype(type.stable_id().value()), caors::guid>);

  CHECK(type.valid());
  CHECK(type.id());
  CHECK(type.stable_id().value() == *guid);
  CHECK(type.stable_id().value().string() == "5ed39a97-7b20-4d87-86ac-e62a4a615b10");
}

enum class registered_enum_type {
  first = 1,
  second = 2,
};

TEST_CASE("meta enum - enum builder registers enum type", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  REQUIRE(test_registry_builder.type<registered_enum_type>("caors.test.enum.registered").commit() ==
          caors::error{});
  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type type = test_registry.find_type<registered_enum_type>();

  REQUIRE(type.valid());
  CHECK(type.valid());
  CHECK(type.capability<caors::meta::cap::enumeration>());
  CHECK(type.name() == "caors.test.enum.registered");
}

TEST_CASE("meta type - registration records nested type relationships", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  REQUIRE(test_registry_builder.type<nested_inner_type>("caors.test.type.nested_inner").commit() ==
          caors::error{});
  REQUIRE(test_registry_builder.type<nested_kind_type>("caors.test.type.nested_kind").commit() ==
          caors::error{});
  REQUIRE(test_registry_builder.type<nested_owner_type>("caors.test.type.nested_owner")
              .nested<nested_inner_type>("inner")
              .nested<nested_kind_type>("kind")
              .commit() == caors::error{});

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type kind = test_registry.find_type<nested_kind_type>();
  REQUIRE(kind);

  const caors::meta::type owner = test_registry.find_type<nested_owner_type>();
  REQUIRE(owner);
  const auto nested = owner.nested_types();
  static_assert(std::ranges::random_access_range<decltype(nested)>);
  REQUIRE(nested.size() == 2);
  std::array expected_names{"inner", "kind"};
  std::size_t index = 0;
  for (const auto [name, target] : nested) {
    CHECK(name == expected_names[index++]);
    CHECK(target.same_context_type(owner.find_nested(name)));
  }
  CHECK(nested[0].type.id() == test_registry.find_type<nested_inner_type>().id());
  CHECK(owner.find_nested("inner").name() == "caors.test.type.nested_inner");
  CHECK(owner.find_nested("kind").id() == kind.id());
  CHECK_FALSE(owner.find_nested("missing"));
  CHECK_FALSE(nested.at(99).type);
  CHECK_FALSE(nested.at(99).name);
  CHECK(kind.nested_types().empty());
  CHECK(caors::meta::type{}.nested_types().empty());
}

TEST_CASE("meta type - registration rejects invalid nested type relationships", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  REQUIRE(test_registry_builder
              .type<nested_duplicate_name_type>("caors.test.type.nested_duplicate_name")
              .commit() == caors::error{});
  REQUIRE(
      test_registry_builder.type<nested_duplicate_id_type>("caors.test.type.nested_duplicate_id")
          .commit() == caors::error{});

  CHECK(test_registry_builder
            .type<nested_duplicate_name_owner_type>("caors.test.type.nested_owner_duplicate")
            .nested<nested_duplicate_name_type>("same")
            .nested<nested_duplicate_id_type>("same")
            .commit() == caors::error{caors::meta::registration_errc::duplicate_name});

  CHECK(test_registry_builder
            .type<nested_duplicate_id_owner_type>("caors.test.type.nested_owner_duplicate_id")
            .nested<nested_duplicate_name_type>("first")
            .nested<nested_duplicate_name_type>("second")
            .commit() == caors::error{caors::meta::registration_errc::duplicate_id});

  CHECK(
      test_registry_builder.type<nested_missing_owner_type>("caors.test.type.nested_owner_missing")
          .nested<nested_missing_type>("missing")
          .commit()
          .ok());
  auto failed = test_registry_builder.build();
  REQUIRE_FALSE(failed);
  CHECK(failed.error().cause == caors::meta::registration_errc::missing_type);
  CHECK(failed.error().related == caors::type_id_of<nested_missing_type>());
  REQUIRE(test_registry_builder.type<nested_missing_type>().commit().ok());
  auto owner = test_registry_builder.build().value();
  CHECK(owner.resolve<nested_missing_owner_type>().find_nested("missing"));
}
