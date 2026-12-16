// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：meta_method_registration_rejects_duplicate_method_names_test.cpp

#include "caors/containers/string.h"
#include "caors/memory/arena_resource.h"
#include "caors/memory/tracking.h"
#include "caors/meta/error.h"
#include "caors/meta/registry_builder.h"
#include "meta_method_test_support.h"

using namespace test_meta;
using namespace caors::tests::meta_method;

static_assert(!std::is_copy_constructible_v<caors::meta::invoke_result>);
static_assert(std::is_same_v<decltype(std::declval<caors::meta::invoke_result&>().value()),
                             caors::meta::any&>);
static_assert(std::is_same_v<decltype(std::declval<const caors::meta::invoke_result&>().value()),
                             const caors::meta::any&>);

#if CAORS_HAS_EXCEPTIONS
TEST_CASE("方法匹配失败可查询，已调用的游戏方法原样传播异常", "[meta][method]") {
  namespace meta = caors::meta;
  struct game_error {};
  struct actor {
    void run() { throw game_error{}; }
  };
  meta::registry_builder registry_builder;
  REQUIRE(registry_builder.type<actor>("game.actor").method<&actor::run>("run").commit().ok());
  const auto registry_owner = registry_builder.build().value();
  const auto& registry = *registry_owner;
  const auto type = registry.find_type<actor>();
  actor object;
  const auto host = meta::make_any_ref(type, object);
  const auto group = type.find_overloads("run");
  const auto method = group.single();
  REQUIRE(method);
  int extra{};
  std::array args{caors::arg(
      caors::meta::make_any_ref(caors::meta::resolve<decltype(extra)>(*registry_owner), extra))};
  CHECK(method.invoke(host, args).failure_reason() ==
        meta::invoke_failure_reason::argument_mismatch);
  CHECK_THROWS_AS(method.invoke(host), game_error);
  CHECK_THROWS_AS(group.invoke(host), game_error);
}
#endif

TEST_CASE("普通成员方法延迟创建附加数据并在移动后保留注解", "[meta][method]") {
  namespace meta = caors::meta;
  caors::tracking_resource resource;
  {
    auto record = meta::detail::make_method_record<&duplicate_method_actor::first>(
        caors::string_name{"first"}, &resource);
    REQUIRE(record.valid());
    CHECK_FALSE(record.metadata().find<int>());
    CHECK(record.parameters().default_count() == 0);
    CHECK(resource.statistics().allocation_count == 0);

    REQUIRE(record.ensure_metadata().emplace<int>(42).ok());
    CHECK(resource.statistics().allocation_count > 0);
    auto moved = std::move(record);
    const auto& frozen = std::as_const(moved);
    REQUIRE(frozen.metadata().find<int>());
    CHECK(*frozen.metadata().find<int>() == 42);
    duplicate_method_actor object;
    CHECK(frozen.invoke(&object, true, std::span<const caors::argument>{}));
  }
  CHECK(resource.statistics().bytes_in_use == 0);
}

TEST_CASE("方法记录移动后仍拥有大捕获，签名查询不调用目标", "[meta][method]") {
  namespace meta = caors::meta;
  int calls = 0;
  std::array<int, 32> captured{};
  captured.back() = 42;
  auto record = meta::detail::make_global_callable_method_record(
      caors::string_name{"sample"},
      [captured, &calls]() {
        ++calls;
        return captured.back();
      },
      nullptr);
  auto moved = std::move(record);
  std::span<const caors::argument> args;
  REQUIRE(moved.matches_arguments(args));
  CHECK(moved.signature().return_kind == meta::invoke_result_kind::value);
  CHECK(moved.parameter_count() == 0);
  CHECK(calls == 0);
  auto result = moved.invoke(nullptr, false, args);
  REQUIRE(result.try_cast<const int>());
  CHECK(*result.try_cast<const int>() == 42);
  CHECK(calls == 1);
}

TEST_CASE("meta - class builder rejects duplicate method signatures", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  CHECK(test_registry_builder.type<duplicate_method_actor>("caors.test.meta.duplicate_method_actor")
            .method<&duplicate_method_actor::first>("update")
            .method<&duplicate_method_actor::second>("update")
            .commit() == caors::meta::registration_errc::duplicate_method);
}

// 原测试文件：meta_method_method_view_describes_member_function_signatures_test.cpp

#include "meta_method_test_support.h"

using namespace test_meta;
using namespace caors::tests::meta_method;
TEST_CASE("meta - method view describes member function signatures", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  register_method_type(test_registry_builder);
  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type reflected = test_registry.find_type("caors.test.meta.method_actor");

  CHECK(reflected.methods().size() == 3);

  const caors::meta::method add = require_method(reflected, "add");
  CHECK(add.name() == "add");
  CHECK_FALSE(add.const_method());
  CHECK_FALSE(add.get_return_type());
  REQUIRE(add.parameter_count() == 1);
  REQUIRE(add.get_parameter_type(0).has_value());
  CHECK(add.get_parameter_type(0)->id() == registered_type_id(test_registry, "i32"));
  CHECK(add.get_parameter_type(0)->name() == "i32");

  const caors::meta::method score = require_method(reflected, "score");
  CHECK(score.name() == "score");
  CHECK(score.const_method());
  CHECK(score.get_return_type().id() == registered_type_id(test_registry, "i32"));
  CHECK(score.get_return_type().name() == "i32");
  CHECK(score.parameter_count() == 0);
  CHECK(score.parameters().empty());

  const caors::meta::method invalid;
  CHECK(invalid.parameters().empty());
  CHECK(invalid.return_kind() == caors::meta::invoke_result_kind::failed);

  CHECK_FALSE(reflected.methods().at(100));
  CHECK_FALSE(reflected.find_overloads("missing"));
}

TEST_CASE("方法签名按声明顺序区分值、可写引用、只读引用和右值引用参数", "[meta][method]") {
  namespace meta = caors::meta;
  struct sample {
    void update(int, float&, const int&, int&&) {}
  };
  meta::registry_builder registry_builder;
  REQUIRE(registry_builder.type<sample>("local.method_signature")
              .method<&sample::update>("update")
              .commit()
              .ok());
  const auto registry_owner = registry_builder.build().value();
  const auto& registry = *registry_owner;
  const auto method = require_method(registry.find_type("local.method_signature"), "update");
  const auto parameters = method.parameters();
  const std::array expected{
      meta::parameter_descriptor{caors::type_id_of<int>(), meta::parameter_mode::value},
      meta::parameter_descriptor{caors::type_id_of<float>(),
                                 meta::parameter_mode::mutable_reference},
      meta::parameter_descriptor{caors::type_id_of<int>(), meta::parameter_mode::const_reference},
      meta::parameter_descriptor{caors::type_id_of<int>(), meta::parameter_mode::rvalue_reference}};
  REQUIRE(parameters.size() == expected.size());
  for (std::size_t i = 0; i < expected.size(); ++i)
    CHECK(parameters[i] == expected[i]);
}

TEST_CASE("meta - method set groups overloaded methods", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::error result =
      test_registry_builder.type<overloaded_method_actor>("caors.test.meta.overloaded_method_actor")
          .method<static_cast<void (overloaded_method_actor::*)(int)>(
              &overloaded_method_actor::update)>("update")
          .method<static_cast<void (overloaded_method_actor::*)(float)>(
              &overloaded_method_actor::update)>("update")
          .method<static_cast<int (overloaded_method_actor::*)() const>(
              &overloaded_method_actor::update)>("update")
          .commit();
  REQUIRE((result == caors::error{} || result == caors::meta::registration_errc::duplicate_method));

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type reflected =
      test_registry.find_type("caors.test.meta.overloaded_method_actor");
  REQUIRE(reflected);
  CHECK(reflected.methods().size() == 1);

  const caors::meta::overloads update = reflected.find_overloads("update");
  REQUIRE(update);
  CHECK(update.name() == "update");
  const auto overloads = update.methods();
  REQUIRE(overloads.size() == 3);
  CHECK_FALSE(overloads.at(3));
  static_assert(std::ranges::forward_range<const caors::meta::overloads>);
  CHECK(update.size() == overloads.size());
  CHECK_FALSE(update.empty());
  CHECK_FALSE(update.at(update.size()));
  const auto missing = reflected.find_overloads("missing");
  CHECK_FALSE(missing);
  CHECK(missing.empty());
  CHECK(missing.methods().empty());
  CHECK(missing.begin() == missing.end());
  CHECK_FALSE(missing.at(0));
  auto it = reflected.find_overloads("update").begin();
  REQUIRE((*it).parameter_count() == 1);
  CHECK((*it++).parameters().front().native == caors::type_id_of<int>());
  REQUIRE((*it).parameter_count() == 1);
  CHECK((*it).parameters().front().native == caors::type_id_of<float>());
  std::size_t index = 0;
  for (const auto overload : reflected.find_overloads("update")) {
    CAPTURE(index);
    if (index < 2) {
      REQUIRE(overload.parameters().size() == 1);
      CHECK(overload.parameters().front().native ==
            (index == 0 ? caors::type_id_of<int>() : caors::type_id_of<float>()));
    } else {
      CHECK(overload.parameters().empty());
      CHECK(overload.const_method());
    }
    ++index;
  }
  CHECK(index == 3);
  CHECK_FALSE(update.single());

  overloaded_method_actor instance{10};
  auto object = caors::meta::make_any_ref(reflected, instance);
  int int_amount = 4;
  std::array<caors::argument, 1> int_arguments{caors::arg(caors::meta::make_any_ref(
      caors::meta::resolve<decltype(int_amount)>(*test_registry_owner), int_amount))};
  CHECK(update.invoke(object, int_arguments).kind() == caors::meta::invoke_result_kind::void_value);
  CHECK(instance.value == 14);

  float float_amount = 2.0F;
  std::array<caors::argument, 1> float_arguments{caors::arg(caors::meta::make_any_ref(
      caors::meta::resolve<decltype(float_amount)>(*test_registry_owner), float_amount))};
  CHECK(update.invoke(object, float_arguments).kind() ==
        caors::meta::invoke_result_kind::void_value);
  CHECK(instance.value == 16);

  const caors::meta::method getter = update.resolve(std::span<const caors::meta::argument>{});
  REQUIRE(getter);
  CHECK(getter.const_method());

  caors::meta::invoke_result result_value =
      update.invoke(caors::meta::make_any_ref(reflected, std::as_const(instance)));
  REQUIRE(result_value.has_value());
  const int* value = result_value.try_cast<const int>();
  REQUIRE(value != nullptr);
  CHECK(*value == 16);
}

TEST_CASE("meta - method set uses const context during invoke overload resolution", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::error result =
      test_registry_builder
          .type<const_context_overload_actor>("caors.test.meta.const_context_overload_actor")
          .method<static_cast<int (const_context_overload_actor::*)()>(
              &const_context_overload_actor::read)>("read")
          .method<static_cast<int (const_context_overload_actor::*)() const>(
              &const_context_overload_actor::read)>("read")
          .commit();
  REQUIRE((result == caors::error{} || result == caors::meta::registration_errc::duplicate_id));

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type reflected =
      test_registry.find_type("caors.test.meta.const_context_overload_actor");
  REQUIRE(reflected);
  const caors::meta::overloads read = reflected.find_overloads("read");
  REQUIRE(read);

  const_context_overload_actor instance{5};
  const caors::meta::invoke_result result_value =
      read.invoke(caors::meta::make_any_ref(reflected, std::as_const(instance)));
  REQUIRE(result_value.has_value());
  REQUIRE(result_value.try_cast<const int>() != nullptr);
  CHECK(*result_value.try_cast<const int>() == 15);
  CHECK(instance.value == 5);

  const caors::meta::invoke_result value_result =
      read.invoke(caors::meta::make_any_ref(reflected, std::as_const(instance)));
  REQUIRE(value_result.has_value());
  CHECK(value_result.try_cast<const int>() != nullptr);
  CHECK(*value_result.try_cast<const int>() == 15);
}

// 原测试文件：meta_method_method_view_invokes_mutable_and_const_member_functions_test.cpp

#include "meta_method_test_support.h"

using namespace test_meta;
using namespace caors::tests::meta_method;
TEST_CASE("meta - method view invokes mutable and const member functions", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  register_method_type(test_registry_builder);
  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type reflected = test_registry.find_type("caors.test.meta.method_actor");
  const caors::meta::method add = require_method(reflected, "add");
  const caors::meta::method score = require_method(reflected, "score");

  method_actor instance{3};
  auto object = caors::meta::make_any_ref(reflected, instance);
  int amount = 4;
  std::array<caors::argument, 1> arguments{caors::arg(caors::meta::make_any_ref(
      caors::meta::resolve<decltype(amount)>(*test_registry_owner), amount))};

  CHECK(add.invoke(object, arguments).kind() == caors::meta::invoke_result_kind::void_value);
  CHECK(instance.value == 7);

  caors::meta::invoke_result result = score.invoke(object);
  REQUIRE(result.has_value());
  const int* value = result.try_cast<const int>();
  REQUIRE(value != nullptr);
  CHECK(*value == 14);

  const method_actor& const_instance = instance;
  auto const_result =
      score.try_invoke<int>(caors::meta::make_any_ref(reflected, std::as_const(const_instance)));
  REQUIRE(const_result.has_value());
  CHECK(*const_result == 14);
}

TEST_CASE("meta - method view invokes rvalue reference parameters through arguments", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::error result =
      test_registry_builder.type<rvalue_method_actor>("caors.test.meta.rvalue_method_actor")
          .method<&rvalue_method_actor::take>("take")
          .commit();
  REQUIRE((result == caors::error{} || result == caors::meta::registration_errc::duplicate_method));

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type reflected =
      test_registry.find_type("caors.test.meta.rvalue_method_actor");
  REQUIRE(reflected);
  const caors::meta::method take = reflected.find_overloads("take").single();
  REQUIRE(take);

  rvalue_method_actor instance{};
  auto object = caors::meta::make_any_ref(reflected, instance);

  int lvalue = 12;
  std::array<caors::meta::argument, 1> lvalue_arguments{caors::arg(caors::meta::make_any_ref(
      caors::meta::resolve<decltype(lvalue)>(*test_registry_owner), lvalue))};
  CHECK_FALSE(take.invoke(object, lvalue_arguments));
  CHECK(instance.value == 0);

  auto movable = 21;
  std::array<caors::meta::argument, 1> rvalue_arguments{
      caors::meta::argument::move(caors::meta::make_any_ref(
          caors::meta::resolve<decltype(movable)>(*test_registry_owner), movable))};
  CHECK(take.invoke(object, rvalue_arguments).kind() ==
        caors::meta::invoke_result_kind::void_value);
  CHECK(instance.value == 21);
}

TEST_CASE("meta - method invoke result preserves void value and reference returns", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::error result =
      test_registry_builder.type<invoke_result_actor>("caors.test.meta.invoke_result_actor")
          .method<&invoke_result_actor::set>("set")
          .method<&invoke_result_actor::score>("score")
          .method<&invoke_result_actor::ref>("ref")
          .method<&invoke_result_actor::cref>("cref")
          .commit();
  REQUIRE((result == caors::error{} || result == caors::meta::registration_errc::duplicate_id));

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type reflected =
      test_registry.find_type("caors.test.meta.invoke_result_actor");
  REQUIRE(reflected);

  using kind = caors::meta::invoke_result_kind;
  CHECK(require_method(reflected, "set").return_kind() == kind::void_value);
  CHECK(require_method(reflected, "score").return_kind() == kind::value);
  CHECK(require_method(reflected, "ref").return_kind() == kind::reference);
  CHECK(require_method(reflected, "cref").return_kind() == kind::const_reference);

  invoke_result_actor instance{5};
  auto object = caors::meta::make_any_ref(reflected, instance);

  int next = 7;
  std::array<caors::argument, 1> arguments{caors::arg(
      caors::meta::make_any_ref(caors::meta::resolve<decltype(next)>(*test_registry_owner), next))};
  const caors::meta::invoke_result set_result =
      reflected.find_overloads("set").invoke(object, arguments);
  REQUIRE(set_result);
  CHECK(set_result.kind() == caors::meta::invoke_result_kind::void_value);
  CHECK(instance.value == 7);

  caors::meta::invoke_result score_result = reflected.find_overloads("score").invoke(
      caors::meta::make_any_ref(reflected, std::as_const(instance)));
  REQUIRE(score_result);
  CHECK(score_result.kind() == caors::meta::invoke_result_kind::value);
  const int* score = score_result.try_cast<const int>();
  REQUIRE(score != nullptr);
  CHECK(*score == 21);

  caors::meta::invoke_result ref_result = reflected.find_overloads("ref").invoke(object);
  REQUIRE(ref_result);
  CHECK(ref_result.kind() == caors::meta::invoke_result_kind::reference);
  int* value_ref = ref_result.try_cast<int>();
  REQUIRE(value_ref != nullptr);
  *value_ref = 11;
  CHECK(instance.value == 11);
  CHECK(reflected.find_overloads("ref").invoke(object).has_reference());

  caors::meta::invoke_result cref_result = reflected.find_overloads("cref").invoke(
      caors::meta::make_any_ref(reflected, std::as_const(instance)));
  REQUIRE(cref_result);
  CHECK(cref_result.kind() == caors::meta::invoke_result_kind::const_reference);
  CHECK(cref_result.try_cast<const int>() != nullptr);
  CHECK(cref_result.try_cast<int>() == nullptr);
  CHECK(cref_result.try_cast<const float>() == nullptr);
  const auto& readonly_result = cref_result;
  static_assert(std::is_same_v<decltype(readonly_result.try_cast<int>()), const int*>);
  CHECK(readonly_result.try_cast<int>() == cref_result.try_cast<const int>());
}

TEST_CASE("meta - method default arguments require explicit match option", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::error result =
      test_registry_builder.type<default_argument_actor>("caors.test.meta.default_argument_actor")
          .method<&default_argument_actor::add>("add")(
              caors::meta::registration::default_argument(8))
          .commit();
  REQUIRE((result == caors::error{} || result == caors::meta::registration_errc::duplicate_id));

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type reflected =
      test_registry.find_type("caors.test.meta.default_argument_actor");
  REQUIRE(reflected);
  const caors::meta::overloads add = reflected.find_overloads("add");
  REQUIRE(add);

  int left = 5;
  std::array<caors::argument, 1> arguments{caors::arg(
      caors::meta::make_any_ref(caors::meta::resolve<decltype(left)>(*test_registry_owner), left))};
  CHECK_FALSE(add.resolve(arguments));
  default_argument_actor instance{};
  CHECK_FALSE(add.invoke(caors::meta::make_any_ref(reflected, instance), arguments));

  caors::meta::argument_match_options options{};
  options.allow_default_arguments = true;
  const caors::meta::method resolved = add.resolve(arguments, options);
  REQUIRE(resolved);
  CHECK(resolved.default_argument_count() == 1);

  caors::meta::invoke_result invoke_result =
      add.invoke(caors::meta::make_any_ref(reflected, instance), arguments, options);
  REQUIRE(invoke_result.has_value());
  REQUIRE(invoke_result.try_cast<const int>() != nullptr);
  CHECK(*invoke_result.try_cast<const int>() == 13);
  CHECK(instance.value == 13);

  default_argument_actor value_instance{};
  std::array<caors::argument, 1> value_arguments{caors::arg(
      caors::meta::make_any_ref(caors::meta::resolve<decltype(left)>(*test_registry_owner), left))};
  CHECK_FALSE(add.invoke(caors::meta::make_any_ref(reflected, value_instance), value_arguments));

  const caors::meta::invoke_result value_result =
      add.invoke(caors::meta::make_any_ref(reflected, value_instance), value_arguments, options);
  REQUIRE(value_result.has_value());
  CHECK(value_result.try_cast<const int>() != nullptr);
  CHECK(*value_result.try_cast<const int>() == 13);
  CHECK(value_instance.value == 13);
}

TEST_CASE("meta - method default arguments reject mismatched values", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::error result =
      test_registry_builder
          .type<default_argument_mismatch_actor>("caors.test.meta.default_argument_mismatch_actor")
          .method<&default_argument_mismatch_actor::add>("add")(
              caors::meta::registration::default_argument(1.0F))
          .commit();

  CHECK(result == caors::meta::registration_errc::invalid_field);
}

TEST_CASE("meta - method named arguments require explicit match option", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::error result =
      test_registry_builder.type<named_argument_actor>("caors.test.meta.named_argument_actor")
          .method<&named_argument_actor::add>("add")(
              caors::meta::registration::parameter_name("left"),
              caors::meta::registration::parameter_name("right"))
          .commit();
  REQUIRE((result == caors::error{} || result == caors::meta::registration_errc::duplicate_id));

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type reflected =
      test_registry.find_type("caors.test.meta.named_argument_actor");
  REQUIRE(reflected);
  const caors::meta::overloads add = reflected.find_overloads("add");
  REQUIRE(add);

  int left = 5;
  int right = 8;
  std::array<caors::meta::named_argument, 2> arguments{
      caors::meta::narg("right",
                        caors::meta::make_any_ref(
                            caors::meta::resolve<decltype(right)>(*test_registry_owner), right)),
      caors::meta::narg("left",
                        caors::meta::make_any_ref(
                            caors::meta::resolve<decltype(left)>(*test_registry_owner), left)),
  };
  CHECK_FALSE(add.resolve(arguments));

  caors::meta::argument_match_options options{};
  options.allow_named_arguments = true;
  const caors::meta::method resolved = add.resolve(arguments, options);
  REQUIRE(resolved);
  CHECK(resolved.get_parameter_name(0) == "left");
  CHECK(resolved.get_parameter_name(1) == "right");

  named_argument_actor instance{};
  caors::meta::invoke_result invoke_result =
      add.invoke(caors::meta::make_any_ref(reflected, instance), arguments, options);
  REQUIRE(invoke_result.has_value());
  REQUIRE(invoke_result.try_cast<const int>() != nullptr);
  CHECK(*invoke_result.try_cast<const int>() == 13);
  CHECK(instance.value == 13);

  const auto host = caors::meta::make_any_ref(reflected, instance);
  instance.value = -1;
  for (const char* bad_name : {"right", "missing"}) {
    const std::array invalid{
        caors::meta::narg("right",
                          caors::meta::make_any_ref(
                              caors::meta::resolve<decltype(right)>(*test_registry_owner), right)),
        caors::meta::narg(bad_name,
                          caors::meta::make_any_ref(
                              caors::meta::resolve<decltype(left)>(*test_registry_owner), left))};
    CHECK_FALSE(add.resolve(invalid, options));
    CHECK_FALSE(resolved.matches_arguments(invalid, options));
    CHECK(resolved.invoke(host, invalid, options).failure_reason() ==
          caors::meta::invoke_failure_reason::argument_mismatch);
    CHECK(instance.value == -1);
  }
}

TEST_CASE("meta - method named arguments can use registered defaults", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::error result =
      test_registry_builder
          .type<named_default_argument_actor>("caors.test.meta.named_default_argument_actor")
          .method<&named_default_argument_actor::add>("add")(
              caors::meta::registration::parameter_name("left"),
              caors::meta::registration::parameter_name("right"),
              caors::meta::registration::parameter_name("scale"),
              caors::meta::registration::default_argument(2))
          .commit();
  REQUIRE((result == caors::error{} || result == caors::meta::registration_errc::duplicate_id));

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type reflected =
      test_registry.find_type("caors.test.meta.named_default_argument_actor");
  REQUIRE(reflected);
  const caors::meta::overloads add = reflected.find_overloads("add");
  REQUIRE(add);

  int left = 4;
  int right = 6;
  std::array<caors::meta::named_argument, 2> arguments{
      caors::meta::narg("right",
                        caors::meta::make_any_ref(
                            caors::meta::resolve<decltype(right)>(*test_registry_owner), right)),
      caors::meta::narg("left",
                        caors::meta::make_any_ref(
                            caors::meta::resolve<decltype(left)>(*test_registry_owner), left)),
  };

  caors::meta::argument_match_options options{};
  options.allow_named_arguments = true;
  CHECK_FALSE(add.resolve(arguments, options));

  options.allow_default_arguments = true;
  named_default_argument_actor instance{};
  caors::meta::invoke_result invoke_result =
      add.invoke(caors::meta::make_any_ref(reflected, instance), arguments, options);
  REQUIRE(invoke_result.has_value());
  REQUIRE(invoke_result.try_cast<const int>() != nullptr);
  CHECK(*invoke_result.try_cast<const int>() == 20);
  CHECK(instance.value == 20);
}

TEST_CASE("meta - method named defaults and string conversion compose explicitly", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::error result =
      test_registry_builder
          .type<named_default_conversion_actor>("caors.test.meta.named_default_conversion_actor")
          .method<&named_default_conversion_actor::add>("add")(
              caors::meta::registration::parameter_name("left"),
              caors::meta::registration::parameter_name("right"),
              caors::meta::registration::parameter_name("scale"),
              caors::meta::registration::default_argument(2))
          .commit();
  REQUIRE((result == caors::error{} || result == caors::meta::registration_errc::duplicate_id));

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type reflected =
      test_registry.find_type("caors.test.meta.named_default_conversion_actor");
  REQUIRE(reflected);
  const caors::meta::overloads add = reflected.find_overloads("add");
  REQUIRE(add);

  int left = 4;
  caors::string right{"6"};
  std::array<caors::meta::named_argument, 2> arguments{
      caors::meta::named_argument{
          caors::string_name::try_intern("right").value(),
          caors::meta::argument::move(caors::meta::make_any_ref(
              caors::meta::resolve<decltype(right)>(*test_registry_owner), right))},
      caors::meta::narg("left",
                        caors::meta::make_any_ref(
                            caors::meta::resolve<decltype(left)>(*test_registry_owner), left)),
  };

  caors::meta::argument_match_options options{};
  options.allow_named_arguments = true;
  options.allow_default_arguments = true;
  CHECK_FALSE(add.resolve(arguments, options));

  options.conversion_policy = caors::meta::argument_conversion_policy::string_parse;
  const caors::meta::method_match_result match = add.match(arguments, options);
  REQUIRE(match);
  CHECK(match.kind() == caors::meta::method_match_kind::conversion);

  named_default_conversion_actor instance{};
  const caors::meta::invoke_result invoke_result =
      add.invoke(caors::meta::make_any_ref(reflected, instance), arguments, options);
  REQUIRE(invoke_result.has_value());
  REQUIRE(invoke_result.try_cast<const int>() != nullptr);
  CHECK(*invoke_result.try_cast<const int>() == 20);
  CHECK(instance.value == 20);
}

TEST_CASE("meta - method default arguments keep overload ambiguity explicit", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::error result =
      test_registry_builder
          .type<default_argument_overload_actor>("caors.test.meta.default_argument_overload_actor")
          .method<static_cast<int (default_argument_overload_actor::*)(int)>(
              &default_argument_overload_actor::choose)>("choose")
          .method<static_cast<int (default_argument_overload_actor::*)(int, int)>(
              &default_argument_overload_actor::choose)>("choose")(
              caors::meta::registration::default_argument(1))
          .commit();
  REQUIRE((result == caors::error{} || result == caors::meta::registration_errc::duplicate_id));

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type reflected =
      test_registry.find_type("caors.test.meta.default_argument_overload_actor");
  REQUIRE(reflected);
  const caors::meta::overloads choose = reflected.find_overloads("choose");
  REQUIRE(choose);

  int value = 9;
  std::array<caors::argument, 1> arguments{caors::arg(caors::meta::make_any_ref(
      caors::meta::resolve<decltype(value)>(*test_registry_owner), value))};
  CHECK(choose.resolve(arguments));

  caors::meta::argument_match_options options{};
  options.allow_default_arguments = true;
  CHECK_FALSE(choose.resolve(arguments, options));
  default_argument_overload_actor instance{};
  CHECK_FALSE(choose.invoke(caors::meta::make_any_ref(reflected, instance), arguments, options));
}

TEST_CASE("meta - method invoke result owns move-only by-value returns", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::error result =
      test_registry_builder.type<move_only_return_actor>("caors.test.meta.move_only_return_actor")
          .method<&move_only_return_actor::make>("make")
          .commit();
  REQUIRE((result == caors::error{} || result == caors::meta::registration_errc::duplicate_id));

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type reflected =
      test_registry.find_type("caors.test.meta.move_only_return_actor");
  REQUIRE(reflected);
  const caors::meta::method make = reflected.find_overloads("make").single();
  REQUIRE(make);

  int value = 31;
  std::array<caors::argument, 1> arguments{caors::arg(caors::meta::make_any_ref(
      caors::meta::resolve<decltype(value)>(*test_registry_owner), value))};
  move_only_return_actor instance{};
  caors::meta::invoke_result invoke_result =
      make.invoke(caors::meta::make_any_ref(reflected, instance), arguments);
  REQUIRE(invoke_result.has_value());
  auto* returned = invoke_result.try_cast<move_only_return_value>();
  REQUIRE(returned != nullptr);
  CHECK(returned->value == 31);
}

TEST_CASE("meta - method invoke result diagnoses unsupported by-value returns", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::error result =
      test_registry_builder.type<immovable_return_actor>("caors.test.meta.immovable_return_actor")
          .method<&immovable_return_actor::make>("make")
          .commit();
  REQUIRE((result == caors::error{} || result == caors::meta::registration_errc::duplicate_id));

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type reflected =
      test_registry.find_type("caors.test.meta.immovable_return_actor");
  REQUIRE(reflected);
  const caors::meta::method make = reflected.find_overloads("make").single();
  REQUIRE(make);

  int value = 41;
  std::array<caors::argument, 1> arguments{caors::arg(caors::meta::make_any_ref(
      caors::meta::resolve<decltype(value)>(*test_registry_owner), value))};
  immovable_return_actor instance{};
  const caors::meta::invoke_result invoke_result =
      make.invoke(caors::meta::make_any_ref(reflected, instance), arguments);
  REQUIRE(invoke_result.try_cast<const immovable_return_value>());
  CHECK(invoke_result.try_cast<const immovable_return_value>()->value == value);
  CHECK_FALSE(invoke_result.value().clone());
}

TEST_CASE("meta - method numeric safe conversion requires explicit policy", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::error result =
      test_registry_builder
          .type<numeric_conversion_actor>("caors.test.meta.numeric_conversion_actor")
          .method<&numeric_conversion_actor::take_i64>("take_i64")
          .method<&numeric_conversion_actor::take_double>("take_double")
          .commit();
  REQUIRE((result == caors::error{} || result == caors::meta::registration_errc::duplicate_id));

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type reflected =
      test_registry.find_type("caors.test.meta.numeric_conversion_actor");
  REQUIRE(reflected);
  const caors::meta::overloads take_i64 = reflected.find_overloads("take_i64");
  REQUIRE(take_i64);

  int input = 17;
  std::array<caors::argument, 1> arguments{caors::arg(caors::meta::make_any_ref(
      caors::meta::resolve<decltype(input)>(*test_registry_owner), input))};
  CHECK_FALSE(take_i64.resolve(arguments));

  caors::meta::argument_match_options options{};
  options.conversion_policy = caors::meta::argument_conversion_policy::numeric_safe;
  const caors::meta::method resolved = take_i64.resolve(arguments, options);
  REQUIRE(resolved);

  numeric_conversion_actor instance{};
  caors::meta::invoke_result invoke_result =
      take_i64.invoke(caors::meta::make_any_ref(reflected, instance), arguments, options);
  REQUIRE(invoke_result.has_value());
  REQUIRE(invoke_result.try_cast<const int>() != nullptr);
  CHECK(*invoke_result.try_cast<const int>() == 17);
  CHECK(instance.value == 17);

  const caors::meta::overloads take_double = reflected.find_overloads("take_double");
  REQUIRE(take_double);
  float precise = 4.0F;
  std::array<caors::argument, 1> floating_arguments{caors::arg(caors::meta::make_any_ref(
      caors::meta::resolve<decltype(precise)>(*test_registry_owner), precise))};
  invoke_result = take_double.invoke(caors::meta::make_any_ref(reflected, instance),
                                     floating_arguments, options);
  REQUIRE(invoke_result.has_value());
  REQUIRE(invoke_result.try_cast<const int>() != nullptr);
  CHECK(*invoke_result.try_cast<const int>() == 8);
  CHECK(instance.value == 8);
}

TEST_CASE("meta - method numeric safe conversion rejects narrowing", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::error result =
      test_registry_builder.type<numeric_narrowing_actor>("caors.test.meta.numeric_narrowing_actor")
          .method<&numeric_narrowing_actor::take_i64>("take_i64")
          .commit();
  REQUIRE((result == caors::error{} || result == caors::meta::registration_errc::duplicate_id));

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type reflected =
      test_registry.find_type("caors.test.meta.numeric_narrowing_actor");
  REQUIRE(reflected);
  const caors::meta::overloads take_i64 = reflected.find_overloads("take_i64");
  REQUIRE(take_i64);

  double input = 17.0;
  std::array<caors::argument, 1> arguments{caors::arg(caors::meta::make_any_ref(
      caors::meta::resolve<decltype(input)>(*test_registry_owner), input))};
  caors::meta::argument_match_options options{};
  options.conversion_policy = caors::meta::argument_conversion_policy::numeric_safe;
  CHECK_FALSE(take_i64.resolve(arguments, options));
}

TEST_CASE("meta - method numeric safe conversion keeps exact overload priority", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::error result =
      test_registry_builder
          .type<numeric_conversion_overload_actor>(
              "caors.test.meta.numeric_conversion_overload_actor")
          .method<static_cast<int (numeric_conversion_overload_actor::*)(int)>(
              &numeric_conversion_overload_actor::select)>("select")
          .method<static_cast<int (numeric_conversion_overload_actor::*)(long long)>(
              &numeric_conversion_overload_actor::select)>("select")
          .commit();
  REQUIRE((result == caors::error{} || result == caors::meta::registration_errc::duplicate_id));

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type reflected =
      test_registry.find_type("caors.test.meta.numeric_conversion_overload_actor");
  REQUIRE(reflected);
  const caors::meta::overloads select = reflected.find_overloads("select");
  REQUIRE(select);

  int input = 7;
  std::array<caors::argument, 1> arguments{caors::arg(caors::meta::make_any_ref(
      caors::meta::resolve<decltype(input)>(*test_registry_owner), input))};
  caors::meta::argument_match_options options{};
  options.conversion_policy = caors::meta::argument_conversion_policy::numeric_safe;

  numeric_conversion_overload_actor instance{};
  caors::meta::invoke_result invoke_result =
      select.invoke(caors::meta::make_any_ref(reflected, instance), arguments, options);
  REQUIRE(invoke_result.has_value());
  REQUIRE(invoke_result.try_cast<const int>() != nullptr);
  CHECK(*invoke_result.try_cast<const int>() == 7);
  CHECK(instance.value == 7);
}

TEST_CASE("meta - method numeric safe conversion reports overload ambiguity", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::error result =
      test_registry_builder
          .type<numeric_conversion_ambiguous_actor>(
              "caors.test.meta.numeric_conversion_ambiguous_actor")
          .method<static_cast<int (numeric_conversion_ambiguous_actor::*)(long long)>(
              &numeric_conversion_ambiguous_actor::select)>("select")
          .method<static_cast<int (numeric_conversion_ambiguous_actor::*)(double)>(
              &numeric_conversion_ambiguous_actor::select)>("select")
          .commit();
  REQUIRE((result == caors::error{} || result == caors::meta::registration_errc::duplicate_id));

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type reflected =
      test_registry.find_type("caors.test.meta.numeric_conversion_ambiguous_actor");
  REQUIRE(reflected);
  const caors::meta::overloads select = reflected.find_overloads("select");
  REQUIRE(select);

  int input = 7;
  std::array<caors::argument, 1> arguments{caors::arg(caors::meta::make_any_ref(
      caors::meta::resolve<decltype(input)>(*test_registry_owner), input))};
  caors::meta::argument_match_options options{};
  options.conversion_policy = caors::meta::argument_conversion_policy::numeric_safe;

  CHECK_FALSE(select.resolve(arguments, options));
  const caors::meta::method_match_result match = select.match(arguments, options);
  CHECK(match.kind() == caors::meta::method_match_kind::ambiguous);
  CHECK(match.is_ambiguous());
  numeric_conversion_ambiguous_actor instance{};
  const caors::meta::invoke_result invoke_failure =
      select.invoke(caors::meta::make_any_ref(reflected, instance), arguments, options);
  CHECK_FALSE(invoke_failure);
  CHECK(invoke_failure.failure_reason() == caors::meta::invoke_failure_reason::ambiguous_overload);
}

TEST_CASE("meta - method string parse conversion requires explicit policy", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::error result =
      test_registry_builder
          .type<string_parse_conversion_actor>("caors.test.meta.string_parse_conversion_actor")
          .method<&string_parse_conversion_actor::take_int>("take_int")
          .method<&string_parse_conversion_actor::take_bool>("take_bool")
          .method<&string_parse_conversion_actor::take_double>("take_double")
          .commit();
  REQUIRE((result == caors::error{} || result == caors::meta::registration_errc::duplicate_id));

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type reflected =
      test_registry.find_type("caors.test.meta.string_parse_conversion_actor");
  REQUIRE(reflected);
  const caors::meta::overloads take_int = reflected.find_overloads("take_int");
  REQUIRE(take_int);

  caors::string input{"42"};
  std::array<caors::argument, 1> arguments{caors::arg(caors::meta::make_any_ref(
      caors::meta::resolve<decltype(input)>(*test_registry_owner), input))};
  CHECK_FALSE(take_int.resolve(arguments));

  caors::meta::argument_match_options options{};
  options.conversion_policy = caors::meta::argument_conversion_policy::string_parse;
  const caors::meta::method resolved = take_int.resolve(arguments, options);
  REQUIRE(resolved);

  string_parse_conversion_actor instance{};
  caors::meta::invoke_result invoke_result =
      take_int.invoke(caors::meta::make_any_ref(reflected, instance), arguments, options);
  REQUIRE(invoke_result.has_value());
  REQUIRE(invoke_result.try_cast<const int>() != nullptr);
  CHECK(*invoke_result.try_cast<const int>() == 42);
  CHECK(instance.value == 42);

  const caors::meta::overloads take_bool = reflected.find_overloads("take_bool");
  REQUIRE(take_bool);
  caors::string_name bool_input{"true"};
  std::array<caors::argument, 1> bool_arguments{caors::arg(caors::meta::make_any_ref(
      caors::meta::resolve<decltype(bool_input)>(*test_registry_owner), bool_input))};
  invoke_result =
      take_bool.invoke(caors::meta::make_any_ref(reflected, instance), bool_arguments, options);
  REQUIRE(invoke_result.has_value());
  REQUIRE(invoke_result.try_cast<const int>() != nullptr);
  CHECK(*invoke_result.try_cast<const int>() == 1);

  const caors::meta::overloads take_double = reflected.find_overloads("take_double");
  REQUIRE(take_double);
  std::string_view double_input{"3.5"};
  std::array<caors::argument, 1> double_arguments{caors::arg(caors::meta::make_any_ref(
      caors::meta::resolve<decltype(double_input)>(*test_registry_owner), double_input))};
  invoke_result =
      take_double.invoke(caors::meta::make_any_ref(reflected, instance), double_arguments, options);
  REQUIRE(invoke_result.has_value());
  REQUIRE(invoke_result.try_cast<const int>() != nullptr);
  CHECK(*invoke_result.try_cast<const int>() == 7);
}

TEST_CASE("meta - method temporary arguments use and rewind explicit scratch resource", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::error result =
      test_registry_builder
          .type<string_parse_conversion_actor>("caors.test.meta.string_parse_conversion_actor")
          .method<&string_parse_conversion_actor::take_int>("take_int")
          .method<&string_parse_conversion_actor::take_bool>("take_bool")
          .method<&string_parse_conversion_actor::take_double>("take_double")
          .commit();
  REQUIRE((result == caors::error{} || result == caors::meta::registration_errc::duplicate_id));

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::overloads take_int =
      test_registry.find_type("caors.test.meta.string_parse_conversion_actor")
          .find_overloads("take_int");
  REQUIRE(take_int);

  caors::tracking_resource upstream;
  caors::arena_resource scratch{64, &upstream};
  caors::string input{"42"};
  std::array<caors::argument, 1> arguments{caors::arg(caors::meta::make_any_ref(
      caors::meta::resolve<decltype(input)>(*test_registry_owner), input))};
  caors::meta::argument_match_options options{};
  options.conversion_policy = caors::meta::argument_conversion_policy::string_parse;
  options.scratch_resource = &scratch;

  const std::size_t rewind_count = scratch.statistics().rewind_count;
  string_parse_conversion_actor instance{};
  const auto host =
      caors::meta::make_any_ref(test_registry.find_type<string_parse_conversion_actor>(), instance);
  REQUIRE(take_int.invoke(host, arguments, options).has_value());
  const auto warm = upstream.statistics();
  REQUIRE(take_int.invoke(host, arguments, options).has_value());
  CHECK(upstream.statistics().allocation_count == warm.allocation_count);
  CHECK(instance.value == 42);
  CHECK(scratch.active_scope_count() == 0);
  CHECK(scratch.statistics().bytes_in_use == 0);
  CHECK(scratch.statistics().rewind_count > rewind_count);
}

TEST_CASE("meta - method string parse conversion rejects invalid text", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::error result =
      test_registry_builder
          .type<string_parse_conversion_actor>("caors.test.meta.string_parse_conversion_actor")
          .method<&string_parse_conversion_actor::take_int>("take_int")
          .method<&string_parse_conversion_actor::take_bool>("take_bool")
          .method<&string_parse_conversion_actor::take_double>("take_double")
          .commit();
  REQUIRE((result == caors::error{} || result == caors::meta::registration_errc::duplicate_id));

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type reflected =
      test_registry.find_type("caors.test.meta.string_parse_conversion_actor");
  REQUIRE(reflected);
  const caors::meta::overloads take_int = reflected.find_overloads("take_int");
  REQUIRE(take_int);

  caors::string input{"not-number"};
  std::array<caors::argument, 1> arguments{caors::arg(caors::meta::make_any_ref(
      caors::meta::resolve<decltype(input)>(*test_registry_owner), input))};
  caors::meta::argument_match_options options{};
  options.conversion_policy = caors::meta::argument_conversion_policy::string_parse;
  CHECK_FALSE(take_int.resolve(arguments, options));

  string_parse_conversion_actor instance{};
  const caors::meta::invoke_result invoke_failure =
      take_int.invoke(caors::meta::make_any_ref(reflected, instance), arguments, options);
  CHECK_FALSE(invoke_failure);
  CHECK(invoke_failure.failure_reason() == caors::meta::invoke_failure_reason::argument_mismatch);
}

TEST_CASE("meta - method string parse conversion reports overload ambiguity", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::error result =
      test_registry_builder
          .type<string_parse_ambiguous_actor>("caors.test.meta.string_parse_ambiguous_actor")
          .method<static_cast<int (string_parse_ambiguous_actor::*)(int)>(
              &string_parse_ambiguous_actor::select)>("select")
          .method<static_cast<int (string_parse_ambiguous_actor::*)(bool)>(
              &string_parse_ambiguous_actor::select)>("select")
          .commit();
  REQUIRE((result == caors::error{} || result == caors::meta::registration_errc::duplicate_id));

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type reflected =
      test_registry.find_type("caors.test.meta.string_parse_ambiguous_actor");
  REQUIRE(reflected);
  const caors::meta::overloads select = reflected.find_overloads("select");
  REQUIRE(select);

  caors::string input{"1"};
  std::array<caors::argument, 1> arguments{caors::arg(caors::meta::make_any_ref(
      caors::meta::resolve<decltype(input)>(*test_registry_owner), input))};
  caors::meta::argument_match_options options{};
  options.conversion_policy = caors::meta::argument_conversion_policy::string_parse;

  CHECK_FALSE(select.resolve(arguments, options));
  const caors::meta::method_match_result match = select.match(arguments, options);
  CHECK(match.kind() == caors::meta::method_match_kind::ambiguous);

  string_parse_ambiguous_actor instance{};
  const caors::meta::invoke_result invoke_failure =
      select.invoke(caors::meta::make_any_ref(reflected, instance), arguments, options);
  CHECK_FALSE(invoke_failure);
  CHECK(invoke_failure.failure_reason() == caors::meta::invoke_failure_reason::ambiguous_overload);
}

TEST_CASE("meta - method string parse conversion works through value arguments", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::error result =
      test_registry_builder
          .type<string_parse_conversion_actor>("caors.test.meta.string_parse_conversion_actor")
          .method<&string_parse_conversion_actor::take_int>("take_int")
          .method<&string_parse_conversion_actor::take_bool>("take_bool")
          .method<&string_parse_conversion_actor::take_double>("take_double")
          .commit();
  REQUIRE((result == caors::error{} || result == caors::meta::registration_errc::duplicate_id));

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type reflected =
      test_registry.find_type("caors.test.meta.string_parse_conversion_actor");
  REQUIRE(reflected);
  const caors::meta::overloads take_int = reflected.find_overloads("take_int");
  REQUIRE(take_int);

  const auto input_1 = caors::string{"24"};
  std::array<caors::argument, 1> arguments{caors::arg(caors::meta::make_any_ref(
      caors::meta::resolve<decltype(input_1)>(*test_registry_owner), input_1))};
  caors::meta::argument_match_options options{};
  options.conversion_policy = caors::meta::argument_conversion_policy::string_parse;

  string_parse_conversion_actor instance{};
  const caors::meta::invoke_result invoke_result =
      take_int.invoke(caors::meta::make_any_ref(reflected, instance), arguments, options);
  REQUIRE(invoke_result);
  REQUIRE(invoke_result.try_cast<const int>() != nullptr);
  CHECK(*invoke_result.try_cast<const int>() == 24);
  CHECK(instance.value == 24);
}

TEST_CASE("meta - method string parse conversion supports named scalars and enum", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  auto enum_builder =
      test_registry_builder.type<string_parse_state>("caors.test.meta.string_parse_state");
  enum_builder.value("idle", string_parse_state::idle)
      .value("running", string_parse_state::running)
      .value("on", string_parse_state::running);
  const caors::error enum_result = enum_builder.commit();
  REQUIRE((enum_result == caors::error{} ||
           enum_result == caors::meta::registration_errc::duplicate_id));

  const caors::error actor_result =
      test_registry_builder
          .type<string_parse_extended_actor>("caors.test.meta.string_parse_extended_actor")
          .method<&string_parse_extended_actor::take_label>("take_label")
          .method<&string_parse_extended_actor::take_guid>("take_guid")
          .method<&string_parse_extended_actor::take_type_guid>("take_type_guid")
          .method<&string_parse_extended_actor::take_state>("take_state")
          .commit();
  REQUIRE((actor_result == caors::error{} ||
           actor_result == caors::meta::registration_errc::duplicate_id));

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type reflected =
      test_registry.find_type("caors.test.meta.string_parse_extended_actor");
  REQUIRE(reflected);

  caors::meta::argument_match_options options{};
  options.conversion_policy = caors::meta::argument_conversion_policy::string_parse;

  string_parse_extended_actor instance{};
  caors::string label{"runtime.label"};
  const caors::meta::invoke_result label_result =
      reflected.find_overloads("take_label")
          .invoke(caors::meta::make_any_ref(reflected, instance),
                  std::array{caors::arg(caors::meta::make_any_ref(
                      caors::meta::resolve<decltype(label)>(*test_registry_owner), label))},
                  options);
  REQUIRE(label_result.has_value());
  REQUIRE(label_result.try_cast<const int>() != nullptr);
  CHECK(*label_result.try_cast<const int>() == 1);
  CHECK(instance.label == "runtime.label");

  const caors::string guid_text{"2f6d1f64-7a3a-4db2-9a2d-123456789abc"};
  const caors::meta::invoke_result guid_result =
      reflected.find_overloads("take_guid")
          .invoke(caors::meta::make_any_ref(reflected, instance),
                  std::array{caors::arg(caors::meta::make_any_ref(
                      caors::meta::resolve<decltype(guid_text)>(*test_registry_owner), guid_text))},
                  options);
  REQUIRE(guid_result.has_value());
  CHECK(instance.guid.string() == "2f6d1f64-7a3a-4db2-9a2d-123456789abc");

  const caors::string type_guid_text{"5ed39a97-7b20-4d87-86ac-e62a4a615b10"};
  const caors::meta::invoke_result type_guid_result =
      reflected.find_overloads("take_type_guid")
          .invoke(caors::meta::make_any_ref(reflected, instance),
                  std::array{caors::arg(caors::meta::make_any_ref(
                      caors::meta::resolve<decltype(type_guid_text)>(*test_registry_owner),
                      type_guid_text))},
                  options);
  REQUIRE(type_guid_result.has_value());
  CHECK(instance.type.string() == "5ed39a97-7b20-4d87-86ac-e62a4a615b10");

  const caors::string state_text{"on"};
  const caors::meta::invoke_result state_result =
      reflected.find_overloads("take_state")
          .invoke(
              caors::meta::make_any_ref(reflected, instance),
              std::array{caors::arg(caors::meta::make_any_ref(
                  caors::meta::resolve<decltype(state_text)>(*test_registry_owner), state_text))},
              options);
  REQUIRE(state_result.has_value());
  CHECK(instance.state == string_parse_state::running);
}

TEST_CASE("meta - method custom argument conversion is explicit", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::error source_result =
      test_registry_builder.type<custom_argument_value>("caors.test.meta.custom_argument_value")
          .capability<caors::meta::cap::argument_conversion>({custom_argument_value_conversion})
          .commit();
  REQUIRE((source_result == caors::error{} ||
           source_result == caors::meta::registration_errc::duplicate_id));

  const caors::error actor_result = test_registry_builder
                                        .type<custom_argument_conversion_actor>(
                                            "caors.test.meta.custom_argument_conversion_actor")
                                        .method<&custom_argument_conversion_actor::take>("take")
                                        .commit();
  REQUIRE((actor_result == caors::error{} ||
           actor_result == caors::meta::registration_errc::duplicate_id));

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type reflected =
      test_registry.find_type("caors.test.meta.custom_argument_conversion_actor");
  REQUIRE(reflected);
  const caors::meta::overloads take = reflected.find_overloads("take");
  REQUIRE(take);

  int conversions = 0;
  custom_argument_value input{23, &conversions};
  const auto source = test_registry.find_type<custom_argument_value>();
  std::array<caors::argument, 1> arguments{caors::arg(caors::meta::make_any_ref(source, input))};
  CHECK_FALSE(take.resolve(arguments));
  CHECK(take.match(arguments).kind() == caors::meta::method_match_kind::none);

  caors::meta::argument_match_options options{};
  options.allow_custom_conversions = true;
  const caors::meta::method_match_result match = take.match(arguments, options);
  REQUIRE(match);
  CHECK(match.kind() == caors::meta::method_match_kind::conversion);

  CHECK(conversions == 0);
  custom_argument_conversion_actor instance{};
  const caors::meta::invoke_result invoke_result =
      take.invoke(caors::meta::make_any_ref(reflected, instance), arguments, options);
  REQUIRE(invoke_result.has_value());
  REQUIRE(invoke_result.try_cast<const int>() != nullptr);
  CHECK(*invoke_result.try_cast<const int>() == 23);
  CHECK(instance.value == 23);
  CHECK(conversions == 1);
}

TEST_CASE("实参转换绑定验证来源和转换结果的注册代", "[meta][method]") {
  namespace meta = caors::meta;
  using contract = meta::cap::argument_conversion;
  meta::registry_builder first, second;
  REQUIRE(first.type<custom_argument_value>()
              .capability<contract>({custom_argument_value_conversion})
              .commit()
              .ok());
  const meta::cap::argument_conversion_ops wrong_result{
      &custom_argument_value_can_convert,
      [](const meta::argument&, meta::type) { return meta::make_any<int>(23); }};
  REQUIRE(second.type<custom_argument_value>().capability<contract>({wrong_result}).commit().ok());
  REQUIRE(second.type<custom_argument_conversion_actor>()
              .method<&custom_argument_conversion_actor::take>("take")
              .commit()
              .ok());
  auto a = first.build().value();
  auto b = second.build().value();
  auto source_a = a.resolve<custom_argument_value>();
  auto source_b = b.resolve<custom_argument_value>();
  custom_argument_value input{23};
  auto arg_a = meta::arg(meta::make_any_ref(source_a, input));
  auto arg_b = meta::arg(meta::make_any_ref(source_b, input));
  auto target = b.resolve<int>();
  auto valid = source_a.capability<contract>();
  REQUIRE(valid);
  auto converted = valid.convert(arg_a, target);
  REQUIRE(converted.get_type().same_context_type(target));
  REQUIRE(converted.try_cast<const int>());
  CHECK(*converted.try_cast<const int>() == 23);
  CHECK_FALSE(valid.convert(arg_b, target));
  auto invalid_result = source_b.capability<contract>();
  REQUIRE(invalid_result);
  CHECK_FALSE(invalid_result.convert(arg_b, target));

  custom_argument_conversion_actor instance{};
  const auto host = b.resolve<custom_argument_conversion_actor>();
  const auto take = host.find_overloads("take");
  const std::array args{arg_b};
  meta::argument_match_options options{};
  options.allow_custom_conversions = true;
  REQUIRE(take.match(args, options).kind() == meta::method_match_kind::conversion);
  auto rejected = take.invoke(meta::make_any_ref(host, instance), args, options);
  CHECK(rejected.failure_reason() == meta::invoke_failure_reason::argument_mismatch);
  CHECK(instance.value == 0);
}

TEST_CASE("meta - method invoke result reports direct call failures", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  register_method_type(test_registry_builder);
  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type reflected = test_registry.find_type("caors.test.meta.method_actor");
  const caors::meta::method add = require_method(reflected, "add");

  method_actor instance{};
  float wrong = 1.0F;
  std::array<caors::argument, 1> arguments{caors::arg(caors::meta::make_any_ref(
      caors::meta::resolve<decltype(wrong)>(*test_registry_owner), wrong))};
  const caors::meta::invoke_result mismatch =
      add.invoke(caors::meta::make_any_ref(reflected, instance), arguments);
  CHECK_FALSE(mismatch);
  CHECK(mismatch.failure_reason() == caors::meta::invoke_failure_reason::argument_mismatch);

  const caors::meta::invoke_result const_call =
      add.invoke(caors::meta::make_any_ref(reflected, std::as_const(instance)),
                 std::span<const caors::argument>{});
  CHECK_FALSE(const_call);
  CHECK(const_call.failure_reason() == caors::meta::invoke_failure_reason::const_violation);
}

// 原测试文件：meta_method_method_view_rejects_invalid_calls_test.cpp

#include "meta_method_test_support.h"

using namespace test_meta;
using namespace caors::tests::meta_method;
TEST_CASE("meta - method view rejects invalid calls", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  register_method_type(test_registry_builder);
  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type reflected = test_registry.find_type("caors.test.meta.method_actor");
  const caors::meta::method add = require_method(reflected, "add");
  const caors::meta::method add_to = require_method(reflected, "add_to");

  method_actor instance{5};
  auto object = caors::meta::make_any_ref(reflected, instance);
  float wrong_argument = 2.0F;
  std::array<caors::argument, 1> wrong_arguments{caors::arg(caors::meta::make_any_ref(
      caors::meta::resolve<decltype(wrong_argument)>(*test_registry_owner), wrong_argument))};
  CHECK_FALSE(add.invoke(object, wrong_arguments));
  CHECK(instance.value == 5);

  const method_actor& const_instance = instance;
  auto const_object = caors::meta::make_any_ref(reflected, std::as_const(const_instance));
  int amount = 3;
  std::array<caors::argument, 1> arguments{caors::arg(caors::meta::make_any_ref(
      caors::meta::resolve<decltype(amount)>(*test_registry_owner), amount))};
  CHECK_FALSE(add.invoke(const_object, arguments));
  CHECK(instance.value == 5);

  const int readonly_target = 1;
  std::array<caors::argument, 1> readonly_arguments{caors::arg(caors::meta::make_any_ref(
      caors::meta::resolve<decltype(std::as_const(readonly_target))>(*test_registry_owner),
      std::as_const(readonly_target)))};
  CHECK_FALSE(add_to.invoke(object, readonly_arguments));

  int target = 2;
  std::array<caors::argument, 1> writable_arguments{caors::arg(caors::meta::make_any_ref(
      caors::meta::resolve<decltype(target)>(*test_registry_owner), target))};
  CHECK_FALSE(add_to.invoke(caors::meta::any_ref{}, writable_arguments));
  CHECK_FALSE(add_to.invoke(object, std::span<const caors::meta::argument>{}));
  CHECK_FALSE(add_to.invoke(object, wrong_arguments));
  CHECK_FALSE(add_to.invoke(const_object, writable_arguments));

  CHECK(add_to.invoke(object, writable_arguments).kind() ==
        caors::meta::invoke_result_kind::void_value);
  CHECK(target == 7);
}

TEST_CASE("借用实参保留移动来源且转换临时不能逃逸", "[meta][method]") {
  struct host {
    unsigned calls = 0;
    int value = 0;
    int& remember(long long) {
      ++calls;
      return value;
    }
    const int& current() const { return value; }
    int take(std::unique_ptr<int> item) { return *item; }
  };
  caors::meta::registry_builder registry_builder;
  REQUIRE(registry_builder.type<host>("local.argument_frame")
              .method<&host::remember>("remember")
              .method<&host::current>("current")
              .method<&host::take>("take")
              .commit()
              .ok());
  const auto registry_owner = registry_builder.build().value();
  const auto& registry = *registry_owner;
  const auto type = registry.find_type<host>();
  host object{};
  auto ref = caors::meta::make_any_ref(type, object);
  int small = 1;
  caors::meta::argument_match_options options{};
  options.conversion_policy = caors::meta::argument_conversion_policy::numeric_safe;
  auto rejected = type.find_overloads("remember")
                      .invoke(ref,
                              std::array{caors::arg(caors::meta::make_any_ref(
                                  caors::meta::resolve<decltype(small)>(*registry_owner), small))},
                              options);
  CHECK(rejected.failure_reason() == caors::meta::invoke_failure_reason::unsupported_return_value);
  CHECK(object.calls == 0);
  auto read = type.find_overloads("current").invoke(ref);
  CHECK(read.kind() == caors::meta::invoke_result_kind::const_reference);
  CHECK(read.const_ref().try_cast<const int>() == &object.value);
  CHECK_FALSE(read.ref());
  auto item = std::make_unique<int>(42);
  const auto take = type.find_overloads("take");
  CHECK_FALSE(take.invoke(ref, std::array{caors::arg(caors::meta::make_any_ref(
                                   caors::meta::resolve<decltype(item)>(*registry_owner), item))}));
  auto borrowed = caors::meta::argument::move(
      caors::meta::make_any_ref(caors::meta::resolve<decltype(item)>(*registry_owner), item));
  CHECK(item != nullptr);
  auto moved = take.invoke(ref, std::array{borrowed});
  REQUIRE(moved.try_cast<const int>());
  CHECK(*moved.try_cast<const int>() == 42);
  CHECK(item == nullptr);

  item = std::make_unique<int>(7);
  CHECK_FALSE(type.invoke("take", ref.as_const(), std::move(item)));
  REQUIRE(item);
  auto consumed = type.invoke("take", ref, std::move(item));
  REQUIRE(consumed.try_cast<const int>());
  CHECK(*consumed.try_cast<const int>() == 7);
  CHECK_FALSE(item);
}

TEST_CASE("重载选择与登记顺序无关，真正的歧义不会执行原生方法", "[meta][method]") {
  namespace meta = caors::meta;
  struct sample {
    mutable int calls = 0;
    int mutate(int&) {
      ++calls;
      return 1;
    }
    int inspect(const int&) {
      ++calls;
      return 2;
    }
    int consume(int&&) {
      ++calls;
      return 3;
    }
    int read() {
      ++calls;
      return 4;
    }
    int read_const() const {
      ++calls;
      return 5;
    }
    int exact(int) {
      ++calls;
      return 6;
    }
    int wide(long long) {
      ++calls;
      return 7;
    }
    int real(double) {
      ++calls;
      return 8;
    }
    int mutable_left(int&, const float&) {
      ++calls;
      return 9;
    }
    int readonly_left(const float&, const int&) {
      ++calls;
      return 10;
    }
    int first(int&, const int&) { return ++calls; }
    int second(const int&, int&) { return ++calls; }
  };
  for (bool reverse : {false, true}) {
    CAPTURE(reverse);
    meta::registry_builder registry_builder;
    auto builder = registry_builder.type<sample>("local.overload_order");
    if (reverse) {
      builder.method<&sample::consume>("edit")
          .method<&sample::inspect>("edit")
          .method<&sample::mutate>("edit")
          .method<&sample::read_const>("read")
          .method<&sample::read>("read")
          .method<&sample::exact>("number")
          .method<&sample::real>("number")
          .method<&sample::wide>("number");
    } else {
      builder.method<&sample::mutate>("edit")
          .method<&sample::inspect>("edit")
          .method<&sample::consume>("edit")
          .method<&sample::read>("read")
          .method<&sample::read_const>("read")
          .method<&sample::wide>("number")
          .method<&sample::real>("number")
          .method<&sample::exact>("number");
    }
    using meta::registration::parameter_name;
    builder.method<&sample::first>("cross")(parameter_name("left"), parameter_name("right"))
        .method<&sample::second>("cross")(parameter_name("left"), parameter_name("right"))
        .method<&sample::first>("named")(parameter_name("left"), parameter_name("right"))
        .method<&sample::second>("named")(parameter_name("right"), parameter_name("left"));
    builder
        .method<&sample::mutable_left>("reorder")(parameter_name("left"), parameter_name("right"))
        .method<&sample::readonly_left>("reorder")(parameter_name("right"), parameter_name("left"));
    REQUIRE(builder.commit().ok());
    const auto owner = registry_builder.build().value();
    const auto type = owner.resolve<sample>();
    sample object;
    const auto host = meta::make_any_ref(type, object);
    auto invoke_as = [&](const meta::overloads& methods, const auto& args, int expected,
                         meta::argument_match_options options = {}) {
      REQUIRE(methods.match(args, options).kind() == meta::method_match_kind::exact);
      const auto selected = methods.resolve(args, options);
      REQUIRE(selected);
      auto direct = selected.invoke(host, args, options);
      auto dispatched = methods.invoke(host, args, options);
      REQUIRE(direct.template try_cast<const int>());
      REQUIRE(dispatched.template try_cast<const int>());
      CHECK(*direct.template try_cast<const int>() == expected);
      CHECK(*dispatched.template try_cast<const int>() == expected);
    };
    int input = 0;
    std::array writable{caors::arg(
        caors::meta::make_any_ref(caors::meta::resolve<decltype(input)>(*owner), input))};
    const auto edit = type.find_overloads("edit");
    invoke_as(edit, writable, 1);
    invoke_as(
        edit,
        std::array{caors::arg(caors::meta::make_any_ref(
            caors::meta::resolve<decltype(std::as_const(input))>(*owner), std::as_const(input)))},
        2);
    invoke_as(edit,
              std::array{caors::meta::argument::move(
                  caors::meta::make_any_ref(caors::meta::resolve<decltype(input)>(*owner), input))},
              3);
    meta::argument_match_options convert{};
    convert.conversion_policy = meta::argument_conversion_policy::numeric_safe;
    invoke_as(type.find_overloads("number"), writable, 6, convert);
    const auto read = type.find_overloads("read");
    const std::span<const meta::argument> empty;
    CHECK(read.match(empty).is_ambiguous());
    CHECK_FALSE(read.resolve(empty));
    auto mutable_read = read.invoke(host);
    auto const_read = read.invoke(host.as_const());
    REQUIRE(mutable_read.try_cast<const int>());
    REQUIRE(const_read.try_cast<const int>());
    CHECK(*mutable_read.try_cast<const int>() == 4);
    CHECK(*const_read.try_cast<const int>() == 5);

    meta::argument_match_options named{};
    named.allow_named_arguments = true;
    float right = 0;
    const std::array reordered{
        caors::meta::narg("right", caors::meta::make_any_ref(
                                       caors::meta::resolve<decltype(right)>(*owner), right)),
        caors::meta::narg("left", caors::meta::make_any_ref(
                                      caors::meta::resolve<decltype(input)>(*owner), input))};
    invoke_as(type.find_overloads("reorder"), reordered, 9, named);
    std::array both{
        caors::meta::narg("right", caors::meta::make_any_ref(
                                       caors::meta::resolve<decltype(input)>(*owner), input)),
        caors::meta::narg("left", caors::meta::make_any_ref(
                                      caors::meta::resolve<decltype(input)>(*owner), input))};
    for (const auto key : {"cross", "named"}) {
      const auto methods = type.find_overloads(key);
      const auto before = object.calls;
      CHECK(type.invoke(key, host, input, input).failure_reason() ==
            meta::invoke_failure_reason::ambiguous_overload);
      CHECK(methods.match(both, named).is_ambiguous());
      CHECK_FALSE(methods.resolve(both, named));
      CHECK(methods.invoke(host, both, named).failure_reason() ==
            meta::invoke_failure_reason::ambiguous_overload);
      CHECK(object.calls == before);
    }
  }
}

TEST_CASE("冻结注册代按引用限定保留两个同名原生重载", "[meta][method]") {
  namespace meta = caors::meta;
  struct host {
    int edit(int& x) { return ++x; }
    int edit(const int& x) { return x; }
  };
  meta::registry_builder builder;
  auto entry =
      builder.type<host>(caors::stable_type_id::literal("512f2ea5-7723-44ef-ac59-72581386051a"));
  entry.method<static_cast<int (host::*)(const int&)>(&host::edit)>("edit");
  entry.method<static_cast<int (host::*)(int&)>(&host::edit)>("edit");
  REQUIRE(entry.commit().ok());
  auto frozen = builder.build();
  REQUIRE(frozen);
  host object;
  auto type = frozen->resolve<host>();
  auto methods = type.find_overloads("edit");
  REQUIRE(methods.size() == 2);
  int input = 2;
  auto ref = meta::make_any_ref(frozen->resolve<int>(), input);
  auto native = meta::make_any_ref(type, object);
  REQUIRE(methods.invoke(native, std::array{meta::arg(ref)}));
  CHECK(input == 3);
  REQUIRE(methods.invoke(native, std::array{meta::arg(ref.as_const())}));
  CHECK(input == 3);
}

TEST_CASE("按名调用使用宿主权限和原生实参类别，在执行前检查借用寿命", "[meta][method]") {
  namespace meta = caors::meta;
  struct actor {
    int calls{};
    int edit(int& x) { return ++x; }
    int edit(int&& x) { return x + 10; }
    int read() const { return 9; }
    const int& borrow(const int& x) {
      ++calls;
      return x;
    }
  };

  meta::registry_builder types;
  auto entry =
      types.type<actor>(caors::stable_type_id::literal("a5cb5e35-230c-4bbc-9306-d2f457cc23ec"));
  entry.method<static_cast<int (actor::*)(int&)>(&actor::edit)>("edit")
      .method<static_cast<int (actor::*)(int&&)>(&actor::edit)>("edit")
      .method<&actor::read>("read")
      .method<&actor::borrow>("borrow");
  REQUIRE(entry.commit().ok());
  auto frozen = types.build().value();
  auto type = frozen.resolve<actor>();
  actor object;
  auto host = meta::make_any_ref(type, object);
  int x = 3;
  const auto edit_name = caors::string_name::intern("edit");
  const meta::overloads group = type.find_overloads(edit_name);
  REQUIRE(group.size() == 2);
  CHECK_FALSE(group.single());
  CHECK_FALSE(type.find_method("missing"));
  CHECK_FALSE(type.find_method(caors::string_name{}));
  CHECK_FALSE(meta::type{}.find_method("edit"));
  const meta::method first = type.find_method("edit");
  REQUIRE(first);
  const std::array args{caors::arg(meta::make_any_ref(frozen.resolve<int>(), x))};
  const auto direct = first.invoke(host, args);
  REQUIRE(direct.try_cast<const int>());
  CHECK(*direct.try_cast<const int>() == 4);
  x = 3;
  auto left = type.invoke("edit", host, x);
  REQUIRE(left.try_cast<const int>());
  CHECK(x == 4);
  CHECK(*left.try_cast<const int>() == 4);
  auto right = type.invoke("edit", host, 3);
  REQUIRE(right.try_cast<const int>());
  CHECK(*right.try_cast<const int>() == 13);
  auto read = type.invoke("read", host.as_const());
  REQUIRE(read.try_cast<const int>());
  CHECK(*read.try_cast<const int>() == 9);
  CHECK(type.invoke("edit", host.as_const(), x).failure_reason() ==
        meta::invoke_failure_reason::const_violation);
  CHECK(type.invoke("missing", host).failure_reason() ==
        meta::invoke_failure_reason::invalid_method);
  CHECK(type.invoke("edit", host, 3.0).failure_reason() ==
        meta::invoke_failure_reason::argument_mismatch);
  CHECK(type.invoke("borrow", host, 4).failure_reason() ==
        meta::invoke_failure_reason::unsupported_return_value);
  CHECK(object.calls == 0);
  auto ref = type.invoke("borrow", host, x);
  REQUIRE(ref.has_reference());
  CHECK(ref.const_ref().data() == &x);
  CHECK(object.calls == 1);
}
