// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta.h"
#include "caors/meta/registry_builder.h"

#include <array>
#include <memory>
#include <string>

#include <catch2/catch_all.hpp>

namespace {

int module_test_counter = 7;
const int module_test_limit = 99;

int module_test_add(int left, int right) { return left + right; }

struct module_static_fixture {
  inline static int value = 4;

  static int multiply(int factor) { return value * factor; }
};

} // namespace

TEST_CASE("meta - module registers global properties and functions", "[meta]") {
  module_test_counter = 7;

  caors::meta::registry_builder types;
  auto builder = types.module("caors.test.meta.module.global")
                     .property("counter", &module_test_counter)
                     .property("limit", &module_test_limit)
                     .function("add", &module_test_add);
  REQUIRE(builder.succeeded());
  const auto registry = types.build().value();

  const caors::meta::module module = registry.find_module("caors.test.meta.module.global");
  REQUIRE(module);
  CHECK(module.properties().size() == 2);
  CHECK(module.methods().size() == 1);

  const caors::meta::property counter = module.find_property("counter");
  REQUIRE(counter);
  CHECK_FALSE(counter.get_declaring_type());
  CHECK(counter.get_type().same_context_type(registry.resolve<int>()));
  CHECK_FALSE(caors::meta::property{}.get_declaring_type());
  CHECK_FALSE(caors::meta::method{}.get_declaring_type());
  CHECK(counter.writable());

  const caors::meta::any counter_value = counter.get_any();
  REQUIRE(counter_value.try_cast<const int>() != nullptr);
  CHECK(*counter_value.try_cast<const int>() == 7);

  CHECK(counter.try_set_any(caors::meta::make_any<int>(11)));
  CHECK(module_test_counter == 11);

  const caors::meta::property limit = module.find_property("limit");
  REQUIRE(limit);
  CHECK_FALSE(limit.writable());
  CHECK_FALSE(limit.try_set_any(caors::meta::make_any<int>(12)));
  CHECK(module_test_limit == 99);

  const caors::meta::overloads add = module.find_overloads("add");
  REQUIRE(add);
  CHECK(add.size() == 1);
  const caors::meta::method add_method = add.single();
  REQUIRE(add_method);
  CHECK_FALSE(add_method.get_declaring_type());
  REQUIRE(add_method.parameter_count() == 2);

  const auto input_1 = 3;
  const auto input_2 = 5;
  std::array<caors::argument, 2> arguments{
      caors::arg(caors::meta::make_any_ref(registry.resolve<int>(), input_1)),
      caors::arg(caors::meta::make_any_ref(registry.resolve<int>(), input_2))};
  const caors::meta::invoke_result add_result = add.invoke(arguments);
  REQUIRE(add_result.has_value());
  REQUIRE(add_result.try_cast<const int>() != nullptr);
  CHECK(*add_result.try_cast<const int>() == 8);
}

TEST_CASE("meta - module registers static properties and functions", "[meta]") {
  module_static_fixture::value = 4;

  caors::meta::registry_builder types;
  auto builder = types.module("caors.test.meta.module.static")
                     .property("value", &module_static_fixture::value)
                     .function("multiply", &module_static_fixture::multiply);
  REQUIRE(builder.succeeded());
  const auto registry = types.build().value();

  const caors::meta::module module = registry.find_module("caors.test.meta.module.static");
  REQUIRE(module);

  const caors::meta::property value = module.find_property("value");
  REQUIRE(value);
  CHECK(value.try_set_any(caors::meta::make_any<int>(6)));
  CHECK(module_static_fixture::value == 6);

  const auto input_1 = 7;
  std::array<caors::argument, 1> arguments{
      caors::arg(caors::meta::make_any_ref(registry.resolve<int>(), input_1))};
  const caors::meta::invoke_result result = module.find_overloads("multiply").invoke(arguments);
  REQUIRE(result.has_value());
  REQUIRE(result.try_cast<const int>() != nullptr);
  CHECK(*result.try_cast<const int>() == 42);
}

TEST_CASE("meta - module registers lambda and function object callables", "[meta]") {
  int base = 10;
  int referenced = 5;

  struct multiplier {
    int factor = 1;

    int operator()(int value) const { return value * factor; }
  };

  caors::meta::registry_builder types;
  auto builder = types.module("caors.test.meta.module.callable")
                     .function("add_base", [base](int value) { return base + value; })
                     .function("set_reference", [&referenced](int value) { referenced = value; })
                     .function("reference", [&referenced]() -> int& { return referenced; })
                     .function("multiply", multiplier{3});
  REQUIRE(builder.succeeded());
  const auto registry = types.build().value();

  const caors::meta::module module = registry.find_module("caors.test.meta.module.callable");
  REQUIRE(module);
  CHECK(module.methods().size() == 4);

  const auto input_1 = 7;
  std::array<caors::argument, 1> arguments{
      caors::arg(caors::meta::make_any_ref(registry.resolve<int>(), input_1))};

  caors::meta::invoke_result add_result = module.find_overloads("add_base").invoke(arguments);
  REQUIRE(add_result.has_value());
  REQUIRE(add_result.try_cast<const int>() != nullptr);
  CHECK(*add_result.try_cast<const int>() == 17);

  caors::meta::invoke_result void_result = module.find_overloads("set_reference").invoke(arguments);
  REQUIRE(void_result.succeeded());
  CHECK(void_result.kind() == caors::meta::invoke_result_kind::void_value);
  CHECK(referenced == 7);

  caors::meta::invoke_result ref_result = module.find_overloads("reference").invoke();
  REQUIRE(ref_result.has_reference());
  REQUIRE(ref_result.ref().try_cast<int>() != nullptr);
  *ref_result.ref().try_cast<int>() = 12;
  CHECK(referenced == 12);

  caors::meta::invoke_result multiply_result = module.find_overloads("multiply").invoke(arguments);
  REQUIRE(multiply_result.has_value());
  REQUIRE(multiply_result.try_cast<const int>() != nullptr);
  CHECK(*multiply_result.try_cast<const int>() == 21);
}

TEST_CASE("同名模块按注册代隔离，冻结后拒绝旧构建器写入", "[meta][module]") {
  namespace meta = caors::meta;
  int first = 3;
  int second = 7;
  meta::registry_builder a;
  meta::registry_builder b;
  auto draft = a.module("game");
  // 其他模块触发表扩容后，已有构建器仍须指向原记录。
  for (int i = 0; i < 64; ++i)
    REQUIRE(a.module("extra." + std::to_string(i)).succeeded());
  REQUIRE(draft.property("version", &first).succeeded());
  REQUIRE(a.module("game").function("add", &module_test_add).succeeded());
  REQUIRE(b.module("game").property("version", &second).succeeded());
  const auto ra = a.build().value();
  const auto rb = b.build().value();
  CHECK(draft.property("late", &first).result() == meta::registration_errc::frozen);
  const auto ma = ra.find_module("game");
  const auto mb = rb.find_module("game");
  REQUIRE(ma);
  REQUIRE(mb);
  CHECK_FALSE(ma.find_property("late"));
  CHECK_FALSE(mb.find_overloads("add"));
  CHECK(ma.properties().at(0).get_ref().data() == &first);
  const auto version = ma.find_property("version");
  CHECK(version.get_ref_unchecked(static_cast<const void*>(nullptr)).data() == &first);
  CHECK(version.get_ref_unchecked(static_cast<void*>(nullptr)).try_cast<int>() == &first);
  CHECK(mb.properties().at(0).get_ref().data() == &second);
  CHECK(ra.owns(ma.find_property("version").get_type()));
  CHECK(rb.owns(mb.find_property("version").get_any().get_type()));
  const auto add = ma.methods().at(0);
  const auto method = add.single();
  CHECK(ra.owns(method.get_return_type()));
  REQUIRE(method.get_parameter_type(0));
  CHECK(ra.owns(*method.get_parameter_type(0)));
  const std::array args{caors::arg(meta::make_any_ref(rb.resolve<int>(), second)),
                        caors::arg(meta::make_any_ref(rb.resolve<int>(), second))};
  auto sum = ma.invoke("add", first, 4);
  REQUIRE(sum.try_cast<const int>());
  CHECK(*sum.try_cast<const int>() == 7);
  CHECK(ma.invoke("add", args[0], 4).failure_reason() == meta::invoke_failure_reason::argument_mismatch);
  CHECK_FALSE(add.match(args).value());
  CHECK_FALSE(add.invoke(args));
  CHECK_FALSE(method.invoke(args));
  CHECK_FALSE(ra.find_module("unknown.module"));
  CHECK_FALSE(caors::string_name::find("unknown.module"));
}

TEST_CASE("模块函数返回实参引用时只接受可安全借用的原生实参", "[meta][module]") {
  namespace meta = caors::meta;
  int calls = 0;
  meta::registry_builder types;
  const auto borrow = [&calls](const int& value) -> const int& {
    ++calls;
    return value;
  };
  REQUIRE(types.module("game").function("borrow", borrow).succeeded());
  const auto registry = types.build().value();
  const auto game = registry.find_module("game");

  CHECK(game.invoke("borrow", 7).failure_reason() ==
        meta::invoke_failure_reason::unsupported_return_value);
  CHECK(calls == 0);
  const int value = 7;
  const auto result = game.invoke("borrow", value);
  REQUIRE(result.has_reference());
  CHECK(result.const_ref().data() == &value);
  CHECK(calls == 1);
}

TEST_CASE("模块拒绝无效或重复成员，冻结后只暴露已成功注册的成员", "[meta][module]") {
  namespace meta = caors::meta;
  using errc = meta::registration_errc;
  int counter = 0;
  meta::registry_builder types;
  auto draft = types.module("game");
  REQUIRE(draft.property("counter", &counter).function("add", &module_test_add).succeeded());
  REQUIRE(draft.function("identity", [](int value) { return value; }).succeeded());

  CHECK(draft.property("counter", &counter).result() == errc::duplicate_field);
  CHECK(draft.function("ignored", &module_test_add).result() == errc::duplicate_field);
  CHECK(types.module("game").function("add", &module_test_add).result() == errc::duplicate_method);
  CHECK(types.module("game").function("", &module_test_add).result() == errc::invalid_field);
  CHECK(types.module("game").function("", [] {}).result() == errc::invalid_field);
  CHECK(types.module("game").property("", &counter).result() == errc::invalid_field);
  auto invalid = types.module("game");
  CHECK(invalid.function("missing", static_cast<decltype(&module_test_add)>(nullptr)).result() ==
        errc::invalid_argument);
  CHECK(invalid.function("add", &module_test_add).result() == errc::invalid_argument);
  CHECK(types.module("game").property("invalid", static_cast<int*>(nullptr)).result() ==
        errc::invalid_argument);
  REQUIRE(types.module("game").function("add", [](int value) { return value; }).succeeded());
  REQUIRE(types.module("empty").succeeded());

  const auto registry = types.build().value();
  const auto game = registry.find_module("game");
  REQUIRE(game);
  CHECK_FALSE(game.find_overloads("missing"));
  CHECK(game.properties().size() == 1);
  const auto methods = game.methods();
  REQUIRE(methods.size() == 2);
  CHECK(methods.at(0).name() == "add");
  CHECK(methods.at(0).size() == 2);
  const auto add_name = caors::string_name::intern("add");
  const meta::method first = game.find_method(add_name);
  REQUIRE(first);
  CHECK(first.parameter_count() == 2);
  CHECK(game.find_method("add").parameter_count() == 2);
  CHECK_FALSE(game.find_method("ignored"));
  CHECK_FALSE(game.find_method(caors::string_name{}));
  CHECK(game.find_overloads(add_name).size() == 2);
  CHECK_FALSE(game.find_overloads("add").single());
  CHECK(methods.at(0).at(0).parameter_count() == 2);
  CHECK(methods.at(0).at(1).parameter_count() == 1);
  const auto sum = game.invoke("add", 3, 4);
  const auto identity = game.invoke("add", 11);
  REQUIRE(sum.try_cast<const int>());
  REQUIRE(identity.try_cast<const int>());
  CHECK(*sum.try_cast<const int>() == 7);
  CHECK(*identity.try_cast<const int>() == 11);
  CHECK(methods.at(1).name() == "identity");
  CHECK(methods.at(1).size() == 1);
  CHECK_FALSE(game.find_property("invalid"));
  CHECK_FALSE(game.find_overloads("ignored"));
  const auto empty = registry.find_module("empty");
  REQUIRE(empty);
  CHECK(empty.properties().size() == 0);
  CHECK(empty.methods().size() == 0);
}

TEST_CASE("模块回调随最后一个注册代持有者释放", "[meta][module]") {
  namespace meta = caors::meta;
  meta::registry_builder builder;
  auto draft = builder.module("lifetime");
  auto state = std::make_shared<int>(5);
  std::weak_ptr<int> observer = state;
  REQUIRE(draft.function("read", [state] { return *state; }).succeeded());
  state.reset();
  {
    const auto registry = builder.build().value();
    auto value = registry.find_module("lifetime").invoke("read");
    REQUIRE(value.try_cast<const int>());
    CHECK(*value.try_cast<const int>() == 5);
    CHECK_FALSE(observer.expired());
  }
  CHECK(observer.expired());
  CHECK(draft.function("late", &module_test_add).result() == meta::registration_errc::frozen);
}
