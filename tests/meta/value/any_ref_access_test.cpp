// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/cap/scalar.h"
#include "caors/meta/property.h"
#include "caors/meta/registry_builder.h"
#include "caors/meta/value/value_path.h"
#include <catch2/catch_all.hpp>

namespace {
namespace meta = caors::meta;
using meta::cap::access;
struct host {
  int number = 3;
  int inspect() const { return number; }
  void increment() { ++number; }
  int add(int delta) { return number += delta; }
};
enum class mode { first, second };
struct setting {
  mode current{};
  mode select(mode item) { return current = item; }
  const mode& read() const { return current; }
};

TEST_CASE("未登记的属性值保留原生记录和所属注册代", "[meta][registry]") {
  meta::registry_builder builder;
  REQUIRE(builder.type<setting>().property<&setting::current>("current").commit().ok());
  const auto registry = builder.build().value();
  const auto field = registry.resolve<setting>().find_property("current");
  REQUIRE(field);
  CHECK(field.get_declaring_type().same_context_type(registry.resolve<setting>()));
  CHECK_FALSE(registry.resolve(caors::type_id_of<mode>()));
  CHECK(field.get_type().same_context_type(registry.resolve<mode>()));
  CHECK(field.get_type().size() == sizeof(mode));
}

TEST_CASE("成员类型、访问器和文本参数转换使用所属注册代", "[meta][registry]") {
  auto build = [](mode selection) {
    meta::registry_builder builder;
    REQUIRE(builder.type<mode>().value("selected", selection).commit().ok());
    REQUIRE(builder.type<setting>()
                .property<&setting::current>("current")
                .property<&setting::read>("read")
                .method<&setting::select>("select")
                .commit()
                .ok());
    return builder.build().value();
  };
  const auto first = build(mode::first);
  const auto second = build(mode::second);
  auto check = [](const meta::registry_ref& registry, mode expected) {
    const auto type = registry.resolve<setting>();
    setting object;
    auto host_ref = meta::make_any_ref(type, object);
    auto method = type.find_overloads("select").single();
    CHECK(registry.owns(method.get_declaring_type()));
    CHECK(registry.owns(method.get_return_type()));
    REQUIRE(method.get_parameter_type(0));
    CHECK(registry.owns(*method.get_parameter_type(0)));
    CHECK_FALSE(method.get_parameter_type(1));
    std::string_view text{"selected"};
    std::array args{meta::arg(meta::make_any_ref(registry.resolve<std::string_view>(), text))};
    meta::argument_match_options options{};
    options.conversion_policy = meta::argument_conversion_policy::string_parse;
    REQUIRE(method.matches_arguments(args, options));
    auto result = method.invoke(host_ref, args, options);
    REQUIRE(result);
    CHECK(registry.owns(result.value().get_type()));
    CHECK(object.current == expected);
    const auto field = type.find_property("current");
    object.current = expected == mode::first ? mode::second : mode::first;
    const auto input = meta::any::copy_from_raw(registry.resolve<std::string_view>(), &text);
    REQUIRE(field.try_set_any(host_ref, input, {meta::argument_conversion_policy::string_parse}));
    CHECK(object.current == expected);
    auto copy = field.get_any(host_ref);
    REQUIRE(registry.owns(copy.get_type()));
    auto view = field.get_ref_unchecked(&object);
    CHECK(registry.owns(view.get_type()));
    CHECK(view.try_cast<mode>() == &object.current);
    const auto getter = type.find_property("read");
    auto read_only = getter.get_ref_unchecked(&std::as_const(object));
    CHECK(registry.owns(read_only.get_type()));
    CHECK_FALSE(read_only.writable());
    CHECK(getter.get_ref(host_ref.as_const()).try_cast<const mode>() == &object.current);
  };
  check(first, mode::first);
  check(second, mode::second);
}
template <typename T>
concept mutable_pointer = requires(const T ref) {
  { ref.data() } -> std::same_as<void*>;
};
template <typename T>
concept writable_ref = requires(T ref) { ref.try_set(4); };
template <typename T>
concept bind_mutable =
    requires(T ref) { ref.template capability<meta::cap::scalar, access::read_write>(); };
template <typename T>
concept can_borrow = requires(T&& v) { std::forward<T>(v).borrow(); };
template <typename T>
concept can_borrow_const = requires(T&& v) { std::forward<T>(v).borrow_const(); };
template <typename T>
concept can_cast = requires(T&& v) { std::forward<T>(v).template try_cast<int>(); };
template <typename T>
concept can_read_data = requires(T&& v) { std::forward<T>(v).data(); };
template <typename T>
concept native_borrow = requires(T&& v) { meta::make_any_ref(std::forward<T>(v)); };
static_assert(!std::convertible_to<meta::const_any_ref, meta::any_ref>);
static_assert(mutable_pointer<meta::any_ref>);
static_assert(
    std::same_as<decltype(std::declval<const meta::const_any_ref&>().data()), const void*>);
static_assert(!mutable_pointer<meta::const_any_ref> && !writable_ref<meta::const_any_ref>);
static_assert(!bind_mutable<meta::const_any_ref> && bind_mutable<meta::any_ref>);
static_assert(!can_borrow<meta::any> && !can_borrow<const meta::any> &&
              can_borrow<const meta::any&>);
static_assert(!can_borrow_const<meta::any> && !can_borrow_const<const meta::any>);
static_assert(!can_cast<meta::any> && !can_cast<const meta::any>);
static_assert(!can_read_data<meta::any> && !can_read_data<const meta::any>);
static_assert(std::same_as<decltype(std::declval<meta::any&>().data()), void*>);
static_assert(std::same_as<decltype(std::declval<const meta::any&>().data()), const void*>);
static_assert(std::same_as<decltype(std::declval<meta::any&>().borrow()), meta::any_ref>);
static_assert(
    std::same_as<decltype(std::declval<const meta::any&>().borrow()), meta::const_any_ref>);
static_assert(std::same_as<decltype(std::declval<const meta::any&>().try_cast<int>()), const int*>);
static_assert(!native_borrow<int> && !native_borrow<const int> && native_borrow<const int&>);

TEST_CASE("原生借用保留 const，拥有值只在左值上出借", "[meta][any-ref]") {
  int n = 7;
  auto mut = meta::make_any_ref(n);
  auto ro = meta::make_any_ref(std::as_const(n));
  static_assert(std::same_as<decltype(ro), meta::const_any_ref>);
  static_assert(std::same_as<decltype(ro.try_cast<int>()), const int*>);
  CHECK(meta::arg(ro).get_type().id() == ro.get_type().id());
  REQUIRE(mut.try_cast<int>() == &n);
  CHECK(mut.as_const().try_cast<int>() == ro.data());
  CHECK_FALSE(ro.try_cast<double>());
  auto owner = meta::make_any<int>(n);
  static_assert(std::same_as<decltype(owner.borrow_const()), meta::const_any_ref>);
  static_assert(std::same_as<decltype(owner.try_cast<int>()), int*>);
  REQUIRE(owner.borrow().try_set(12));
  CHECK(owner.borrow_const().try_cast<int>() == owner.try_cast<const int>());
  CHECK(*std::as_const(owner).borrow().try_cast<int>() == 12);
}

TEST_CASE("类型和对象显式换代后只使用目标代的登记", "[meta][any-ref]") {
  host object;
  meta::registry_builder target_builder;
  REQUIRE(target_builder.type<host>().property<&host::number>("new").commit().ok());
  const auto target = target_builder.build().value();
  meta::registry_builder empty_builder;
  const auto empty = empty_builder.build().value();
  meta::any_ref rebound;
  meta::const_any_ref fallback;
  {
    meta::registry_builder source_builder;
    REQUIRE(source_builder.type<host>().property<&host::number>("old").commit().ok());
    const auto source = source_builder.build().value();
    const auto old_type = source.resolve<host>();
    const auto original = meta::make_any_ref(old_type, object);
    rebound = meta::make_any_ref(target, original);
    fallback = meta::make_any_ref(empty, original.as_const());
    CHECK(target.resolve(old_type).same_context_type(target.resolve<host>()));
    CHECK(source.owns(original.get_type()));
    CHECK(original.get_type().find_property("old"));
    const auto readonly = meta::make_any_ref(old_type, std::as_const(object));
    REQUIRE(readonly);
    CHECK_FALSE(meta::make_any_ref(target, readonly).writable());
  }
  REQUIRE(target.owns(rebound.get_type()));
  CHECK(rebound.try_cast<host>() == &object);
  CHECK_FALSE(rebound.get_type().find_property("old"));
  REQUIRE(rebound.get_type().find_property("new").try_set_any(rebound, meta::make_any<int>(12)));
  CHECK(object.number == 12);
  REQUIRE(empty.owns(fallback.get_type()));
  CHECK_FALSE(empty.resolve(fallback.get_type().id()));
  CHECK(fallback.try_cast<host>() == &object);
  CHECK(fallback.get_type().properties().size() == 0);
  CHECK_FALSE(empty.resolve(caors::type_id_of<host>()));
  CHECK_FALSE(target.resolve(meta::type{}));
  CHECK_FALSE(meta::make_any_ref(meta::registry_ref{}, rebound));
  CHECK_FALSE(meta::make_any_ref(target, meta::const_any_ref{}));
}

TEST_CASE("属性位置与成员调用接受同代宿主并遵守读写权限", "[meta][any-ref]") {
  auto build = [] {
    meta::registry_builder types;
    REQUIRE(types.type<host>(caors::stable_type_id::literal("226c5871-b9df-4ee1-933b-52ca57390dbb"))
                .property<&host::number>("number")
                .method<&host::inspect>("inspect")
                .method<&host::add>("add")
                .method<&host::increment>("increment")
                .commit()
                .ok());
    return types.build().value();
  };
  auto registry = build();
  auto type = registry.resolve<host>();
  host object;
  auto mut = meta::make_any_ref(type, object);
  auto ro = meta::make_any_ref(type, std::as_const(object));
  const auto field = type.find_property("number");
  auto position = field.bind(ro);
  static_assert(std::same_as<decltype(position), meta::const_value_ref>);
  CHECK(position.try_borrow_const().try_cast<int>() == &object.number);
  REQUIRE(field.bind(mut).try_borrow().try_set(8));
  const meta::value_path path{meta::property_step{"number"}};
  auto read_path = meta::read_path(registry, ro, path);
  REQUIRE(read_path);
  CHECK(*read_path->try_cast<int>() == 8);
  REQUIRE(meta::modify_path(registry, mut, path, [](meta::any_ref target) -> caors::result<void> {
    return target.try_set(10)
               ? caors::result<void>{}
               : caors::unexpected{caors::error{meta::registration_errc::invalid_field}};
  }));
  auto inspect = type.find_overloads("inspect");
  auto increment = type.find_overloads("increment");
  auto read = inspect.single().invoke(ro);
  REQUIRE(read);
  REQUIRE(read.try_cast<const int>());
  CHECK(*read.try_cast<const int>() == 10);
  CHECK(increment.invoke(ro).failure_reason() == meta::invoke_failure_reason::const_violation);
  REQUIRE(increment.invoke(mut));
  CHECK(object.number == 11);
  auto other = build();
  auto foreign = meta::make_any_ref(other, mut);
  CHECK(field.get_ref(ro).get_type().same_context_type(registry.resolve<int>()));
  CHECK_FALSE(field.get_ref(foreign));
  CHECK_FALSE(field.try_set_any(foreign, meta::make_any<int>(0)));
  auto add = type.find_overloads("add");
  const int delta = 2;
  std::array foreign_args{meta::arg(meta::make_any_ref(other.resolve<int>(), delta))};
  CHECK_FALSE(add.resolve(foreign_args));
  CHECK_FALSE(add.single().matches_arguments(foreign_args));
  CHECK_FALSE(add.invoke(mut, foreign_args));
  std::array local_args{meta::arg(meta::make_any_ref(registry.resolve<int>(), delta))};
  REQUIRE(add.resolve(local_args));
  REQUIRE(add.invoke(mut, local_args));
  auto returned = inspect.invoke(ro);
  REQUIRE(returned);
  CHECK(returned.value().get_type().same_context_type(registry.resolve<int>()));
  CHECK_FALSE(field.bind(foreign).valid());
  CHECK(inspect.invoke(foreign).failure_reason() == meta::invoke_failure_reason::invalid_object);
}
struct prefix {
  int sentinel = 77;
};
struct derived : prefix, host {};
TEST_CASE("成员调用按同代继承关系调整非首基类地址", "[meta][any-ref]") {
  meta::registry_builder types;
  REQUIRE(types.type<host>(caors::stable_type_id::literal("226c5871-b9df-4ee1-933b-52ca57390dbb"))
              .method<&host::increment>("increment")
              .property<&host::number>("number")
              .commit()
              .ok());
  REQUIRE(
      types.type<derived>(caors::stable_type_id::literal("56c0c5a5-78b2-47c9-a722-1d8b89701bc1"))
          .base<host>()
          .commit()
          .ok());
  auto registry = types.build().value();
  derived object;
  auto native = registry.resolve<derived>();
  auto group = native.find_overloads("increment");
  REQUIRE(group);
  auto ref = meta::make_any_ref(native, object);
  REQUIRE(group.size() == 1);
  REQUIRE(group.methods().front().invoke(ref));
  CHECK(object.number == 4);
  for (auto candidate : native.find_overloads("increment")) {
    REQUIRE(candidate.invoke(ref));
  }
  CHECK(object.number == 5);
  auto field = native.find_property("number");
  REQUIRE(field);
  CHECK(field.get_ref(ref.as_const()).try_cast<int>() == &object.number);
  REQUIRE(field.try_set_any(ref, meta::make_any<int>(20)));
  REQUIRE(group.invoke(ref));
  CHECK(object.number == 21);
  CHECK(object.sentinel == 77);
}
} // namespace
