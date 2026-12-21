// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：meta_registry_registration_can_attach_to_explicit_meta_type_test.cpp

#include "caors/meta/error.h"
#include "caors/meta/registry_builder.h"
#include "meta_registry_view_test_support.h"

using namespace test_meta;

TEST_CASE("Meta 保留已退役注册错误的数字诊断", "[meta]") {
  using caors::meta::registration_errc;
  STATIC_REQUIRE(static_cast<int>(registration_errc::not_found) == 5);
  STATIC_REQUIRE(static_cast<int>(registration_errc::duplicate_id) == 7);
  CHECK(caors::meta::error_category().message(6) == "already exists");
}

TEST_CASE("meta - registration builder commits explicit meta type", "[meta]") {
  caors::meta::registry_builder builder;
  const caors::error status =
      builder.type<explicit_meta_actor>("caors.test.meta.explicit_meta_actor")
          .property<&explicit_meta_actor::id>("id")
          .commit();
  REQUIRE(status == caors::error{});

  const auto registry = builder.build().value();
  const caors::meta::type type = registry.resolve<explicit_meta_actor>();
  REQUIRE(type.valid());

  auto reflected = registry.resolve(type.id());
  REQUIRE(reflected);
  CHECK(reflected.properties().size() == 1);
  CHECK(reflected.find_property("id"));
}

TEST_CASE("meta - native fallback and registered lookup on a frozen generation", "[meta]") {
  const auto generation = caors::meta::registry_builder{}.build().value();
  const auto native = caors::meta::resolve<registry_actor>();
  const auto local = generation.resolve<registry_actor>();
  REQUIRE(native);
  REQUIRE(local);
  CHECK(local.id() == native.id());
  CHECK(generation.owns(local));
  CHECK_FALSE(generation.resolve(local.id()));
  CHECK_FALSE(generation.resolve(caors::stable_type_id{registry_actor_guid}));
}

TEST_CASE("meta - registration builder requires a name", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::error status = test_registry_builder.type<invalid_field_owner>("")
                                  .property<&invalid_field_owner::id>("id")
                                  .commit();

  CHECK(status.failed());
  CHECK(status.code().category() == caors::meta::error_category());
  CHECK(status == caors::meta::registration_errc::invalid_argument);
}

// 原测试文件：meta_registry_registry_registers_and_finds_types_test.cpp

#include "meta_registry_view_test_support.h"

using namespace test_meta;

TEST_CASE("meta - registry registers and finds types", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  REQUIRE(register_registry_actor(test_registry_builder) == caors::error{});

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  CHECK(test_registry.size() == 1);
  const auto by_type = test_registry.find_type<registry_actor>();
  REQUIRE(by_type);
  CHECK_FALSE(test_registry.find_type<view_actor>());

  auto by_name = test_registry.find_type("caors.test.meta.registry_actor");
  REQUIRE(by_name);
  CHECK(by_name.id() == by_type.id());
  CHECK(test_registry.contains(by_name.id()));
  CHECK(by_name.properties().size() == 2);

  auto by_guid = test_registry.find_type(caors::stable_type_id{registry_actor_guid});
  REQUIRE(by_guid);
  CHECK(by_guid.id() == by_name.id());
}

// 原测试文件：meta_registry_registry_registers_child_type_with_parent_test.cpp

#include "meta_registry_view_test_support.h"

using namespace test_meta;

TEST_CASE("meta - registry registers child type with parent", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  const auto registration_ok = [](caors::error status) {
    return status == caors::error{} || status == caors::meta::registration_errc::duplicate_id;
  };

  REQUIRE(registration_ok(test_registry_builder.type<parent_actor>("caors.test.meta.parent_actor")
                              .property<&parent_actor::id>("id")
                              .method<&parent_actor::base_score>("base_score")
                              .commit()));
  REQUIRE(registration_ok(test_registry_builder.type<child_player>("caors.test.meta.child_player")
                              .base<parent_actor>()
                              .property<&child_player::level>("level")
                              .method<&child_player::child_score>("child_score")
                              .commit()));

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const auto reflected_actor = test_registry.find_type("caors.test.meta.parent_actor");
  REQUIRE(reflected_actor);

  auto reflected_player = test_registry.find_type("caors.test.meta.child_player");
  REQUIRE(reflected_player);
  const auto bases = reflected_player.bases();
  REQUIRE(bases.size() == 1);
  CHECK(bases.front().id() == reflected_actor.id());
}

TEST_CASE("meta - type member lookup can include parent hierarchy", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  const auto registration_ok = [](caors::error status) {
    return status == caors::error{} || status == caors::meta::registration_errc::duplicate_id;
  };

  REQUIRE(registration_ok(test_registry_builder.type<parent_actor>("caors.test.meta.parent_actor")
                              .property<&parent_actor::id>("id")
                              .method<&parent_actor::base_score>("base_score")
                              .commit()));
  REQUIRE(registration_ok(test_registry_builder.type<child_player>("caors.test.meta.child_player")
                              .base<parent_actor>()
                              .property<&child_player::level>("level")
                              .method<&child_player::child_score>("child_score")
                              .commit()));

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const auto reflected_actor = test_registry.find_type("caors.test.meta.parent_actor");
  const auto reflected_player = test_registry.find_type("caors.test.meta.child_player");
  REQUIRE(reflected_actor);
  REQUIRE(reflected_player);

  CHECK(reflected_player.declared().properties().size() == 1);
  CHECK(reflected_player.declared().methods().size() == 1);

  CHECK_FALSE(reflected_player.declared().find_property("id"));
  const caors::meta::property inherited_id = reflected_player.find_property("id");
  REQUIRE(inherited_id);
  CHECK(inherited_id.get_declaring_type().same_context_type(reflected_actor));
  CHECK(inherited_id.get_type().same_context_type(test_registry_owner.resolve<int>()));

  CHECK_FALSE(reflected_player.declared().find_overloads("base_score"));
  const caors::meta::overloads inherited_base_score = reflected_player.find_overloads("base_score");
  REQUIRE(inherited_base_score);
  CHECK(inherited_base_score.single().get_declaring_type().id() == reflected_actor.id());

  const caors::meta::property local_level = reflected_player.find_property("level");
  REQUIRE(local_level);
  CHECK(local_level.get_declaring_type().id() == reflected_player.id());

  child_player instance{};
  instance.id = 41;
  instance.level = 6;
  const auto view = caors::meta::make_any_ref(reflected_player, instance);
  const auto local = view.get_type().declared();
  CHECK(local.find_property("level").get_ref(view).data() == &instance.level);
  CHECK(local.find_method("child_score"));
  CHECK(local.find_overloads("child_score").single());
  auto score = local.invoke("child_score", view);
  REQUIRE(score.try_cast<const int>());
  CHECK(*score.try_cast<const int>() == 7);
  CHECK_FALSE(view.get_type().declared().find_property("id"));
  CHECK(view.get_type().find_property("id"));
  CHECK_FALSE(view.get_type().declared().find_overloads("base_score"));
  CHECK(view.get_type().find_overloads("base_score"));
}

// 原测试文件：meta_registry_registry_reports_duplicate_field_test.cpp

#include "meta_registry_view_test_support.h"

using namespace test_meta;

TEST_CASE("meta - registry reports duplicate field", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  REQUIRE(test_registry_builder.type<duplicate_actor>("caors.test.meta.duplicate_actor")
              .property<&duplicate_actor::id>("id")
              .commit() == caors::error{});
  CHECK(test_registry_builder.type<duplicate_actor>("caors.test.meta.duplicate_actor")
            .property<&duplicate_actor::id>("id")
            .commit() == caors::meta::registration_errc::duplicate_id);
}

// 原测试文件：meta_registry_registry_returns_type_and_property_views_test.cpp

#include "meta_registry_view_test_support.h"

using namespace test_meta;

TEST_CASE("meta - registry returns type and property views", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::error register_status = register_view_actor(test_registry_builder);
  REQUIRE((register_status == caors::error{} ||
           register_status == caors::meta::registration_errc::duplicate_id));

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  auto reflected = test_registry.find_type("caors.test.meta.view_actor");
  REQUIRE(reflected);
  CHECK(reflected.valid());
  CHECK(reflected.id() == registered_type_id(test_registry, "caors.test.meta.view_actor"));
  CHECK(reflected.name() == "caors.test.meta.view_actor");
  CHECK(reflected.stable_id().value() == view_actor_guid);
  CHECK(reflected.properties().size() == 2);

  auto id = reflected.properties().at(0);
  REQUIRE(id);
  CHECK(id.valid());
  CHECK(id.name() == "id");
  CHECK(id.get_type().name() == "i32");
  CHECK(id.get_type().id() == registered_type_id(test_registry, "i32"));
  CHECK_FALSE(reflected.properties().at(99));

  auto health = reflected.find_property("health");
  REQUIRE(health);
  CHECK(health.name() == "health");
  CHECK(health.get_type().valid());
  CHECK(health.writable());
  CHECK(health.offset() == offsetof(view_actor, health));
  CHECK(health.size() == sizeof(float));
  CHECK(health.alignment() == alignof(float));

  view_actor instance{1, 25.0F};
  CHECK(health.try_set<float>(caors::meta::make_any_ref(reflected, instance), 90.0F));
  CHECK(instance.health == 90.0F);

  caors::any health_value = health.get_any(caors::meta::make_any_ref(reflected, instance));
  REQUIRE(health_value.valid());
  const float* copied_health = health_value.try_cast<const float>();
  REQUIRE(copied_health != nullptr);
  CHECK(*copied_health == 90.0F);

  const int next_id = 7;
  CHECK(id.try_set_any(caors::meta::make_any_ref(reflected, instance),
                       caors::meta::make_any<int>(next_id)));
  CHECK(instance.id == 7);
}

// 原测试文件：meta_registry_registry_validates_duplicate_fields_test.cpp

#include "meta_registry_view_test_support.h"

using namespace test_meta;

TEST_CASE("meta - registry validates duplicate fields", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  CHECK(test_registry_builder.type<duplicate_field_owner>("caors.test.meta.duplicate_field")
            .property<&duplicate_field_owner::id>("id")
            .property<&duplicate_field_owner::health>("id")
            .commit() == caors::meta::registration_errc::duplicate_field);
}

// 原测试文件：meta_registry_views_remain_valid_for_append_only_registry_test.cpp

#include "meta_registry_view_test_support.h"

using namespace test_meta;

TEST_CASE("meta - published views survive rejected writes", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::error register_status = register_view_actor(test_registry_builder);
  REQUIRE((register_status == caors::error{} ||
           register_status == caors::meta::registration_errc::duplicate_id));

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  auto reflected = test_registry.find_type("caors.test.meta.view_actor");
  REQUIRE(reflected);

  auto field = reflected.find_property("id");
  REQUIRE(field);
  CHECK(reflected.valid());
  CHECK(field.valid());

  CHECK(register_view_actor(test_registry_builder) ==
        caors::meta::registration_errc::invalid_argument);

  CHECK(reflected.valid());
  CHECK(field.valid());
}

TEST_CASE("可见成员保留最近声明和多层基类地址，declared 只枚举本地成员",
          "[meta][property][method]") {
  namespace meta = caors::meta;
  struct prefix {
    int guard = 93;
  };
  struct root {
    int value = 7;
    void increment() { ++value; }
    int read() const { return value; }
    void select(int) { value = 100; }
  };
  struct middle : prefix, root {
    int select() const { return guard; }
  };
  struct leaf : middle {
    int extra = 17;
  };

  static_assert(std::ranges::random_access_range<const meta::property_range>);
  static_assert(std::ranges::random_access_range<const meta::method_range>);
  meta::registry_builder builder;
  REQUIRE(builder.type<root>("range.root")
              .property<&root::value>("value")
              .method<&root::increment>("increment")
              .method<&root::read>("read")
              .method<&root::select>("select")
              .commit()
              .ok());
  REQUIRE(builder.type<middle>("range.middle")
              .base<root>()
              .method<&middle::select>("select")
              .commit()
              .ok());
  REQUIRE(builder.type<leaf>("range.leaf")
              .base<middle>()
              .property<&leaf::extra>("extra")
              .commit()
              .ok());
  auto registry = builder.build().value();
  auto type = registry.resolve<leaf>();
  const auto fields = type.declared().properties();
  REQUIRE(fields.size() == 1);
  CHECK(fields[0].name() == "extra");
  CHECK(type.declared().methods().empty());
  const auto visible = type.properties();
  REQUIRE(visible.size() == 2);
  CHECK(visible[0].name() == "value");
  CHECK(visible[1].name() == "extra");
  CHECK_FALSE(visible.at(2));
  const auto groups = type.methods();
  REQUIRE(groups.size() == 3);
  CHECK(groups[0].name() == "increment");
  CHECK(groups[1].name() == "read");
  CHECK(groups[2].single().get_declaring_type().same_context_type(registry.resolve<middle>()));
  CHECK_FALSE(groups.at(3));
  std::vector<caors::string_name> names;
  for (auto group : registry.resolve<root>().methods())
    names.push_back(group.name());
  REQUIRE(names.size() == 3);
  CHECK(names[0] == "increment");
  CHECK(names[1] == "read");
  CHECK(names[2] == "select");
  CHECK_FALSE(type.declared().find_overloads("read"));

  leaf object{};
  REQUIRE(static_cast<const void*>(&object) !=
          static_cast<const void*>(static_cast<root*>(&object)));
  auto host = meta::make_any_ref(type, object);
  CHECK(visible[0].get_ref(host).data() == &object.value);
  CHECK(groups[1].single().invoke(host.as_const()));
  CHECK(type.invoke("read", host.as_const()));
  CHECK_FALSE(type.declared().invoke("read", host.as_const()));
  const auto field = type.find_property("value");
  REQUIRE(field.get_declaring_type().same_context_type(registry.resolve<root>()));
  REQUIRE(field.permissions());
  CHECK(field.permissions()->borrow);
  CHECK(field.bind(host).try_borrow().data() == &object.value);
  leaf second{};
  const auto second_host = meta::make_any_ref(type, second);
  CHECK(field.get_ref(second_host).data() == &second.value);
  CHECK(field.get_ref(second_host.as_const()).data() == &second.value);
  CHECK(field.bind(second_host.as_const()).try_borrow_const().data() == &second.value);
  const auto replacement = caors::meta::make_any<int>(23);
  REQUIRE(field.try_set_any(second_host, replacement));
  const auto copy = field.get_any(second_host.as_const());
  REQUIRE(copy.try_cast<const int>());
  CHECK(*copy.try_cast<const int>() == 23);
  CHECK(second.value == 23);
  CHECK(second.guard == 93);
  const auto middle_host =
      meta::make_any_ref(registry.resolve<middle>(), static_cast<middle&>(second));
  CHECK(field.get_ref(middle_host).data() == &second.value);
  CHECK(field.bind(middle_host).try_borrow().data() == &second.value);
  root base{};
  CHECK(field.bind(meta::make_any_ref(registry.resolve<root>(), base)).try_borrow().data() ==
        &base.value);
  meta::registry_builder other_builder;
  auto other_registry = other_builder.build().value();
  auto foreign = meta::make_any_ref(other_registry.resolve<leaf>(), second);
  REQUIRE(foreign);
  CHECK_FALSE(field.bind(foreign).valid());
  CHECK_FALSE(field.get_ref(foreign));
  CHECK_FALSE(field.get_any(foreign.as_const()));
  CHECK_FALSE(field.try_set_any(foreign, replacement));
  auto increment = type.find_overloads("increment");
  REQUIRE(increment);
  auto method = increment.resolve();
  REQUIRE(method);
  CHECK(method.invoke(foreign).failure_reason() == meta::invoke_failure_reason::invalid_object);
  CHECK(method.get_declaring_type().same_context_type(registry.resolve<root>()));
  CHECK(method.invoke(host.as_const()).failure_reason() ==
        meta::invoke_failure_reason::const_violation);
  REQUIRE(method.invoke(host));
  CHECK(object.value == 8);
  CHECK(object.guard == 93);
  CHECK_FALSE(type.declared().find_method("read"));
  const auto read_name = caors::string_name::intern("read");
  const meta::method first = type.find_method(read_name);
  REQUIRE(first);
  CHECK(first.get_declaring_type().same_context_type(registry.resolve<root>()));
  auto read = first.invoke(host.as_const());
  REQUIRE(read.try_cast<const int>());
  CHECK(*read.try_cast<const int>() == 8);
  const auto selected = type.find_overloads("select");
  REQUIRE(selected.single());
  CHECK(selected.single().get_declaring_type().same_context_type(registry.resolve<middle>()));
  CHECK(selected.single().parameter_count() == 0);
  CHECK_FALSE(selected.match(
      std::array{meta::arg(meta::make_any_ref(registry.resolve<int>(), object.extra))}));
}

TEST_CASE("多个直接基类分别定位成员，独立基类的同名方法须显式选择", "[meta][registry]") {
  namespace meta = caors::meta;
  struct left {
    int a = 2;
    int read() const { return a; }
  };
  struct right {
    int b = 5;
    int read() const { return b; }
  };
  struct both : left, right {};
  meta::registry_builder builder;
  REQUIRE(builder.type<both>().base<left>().base<right>().commit().ok());
  REQUIRE(builder.type<left>().property<&left::a>("a").method<&left::read>("read").commit().ok());
  const auto incomplete = builder.build();
  REQUIRE_FALSE(incomplete);
  CHECK(incomplete.error().cause == meta::registration_errc::missing_base);
  CHECK(incomplete.error().related == caors::type_id_of<right>());
  REQUIRE(
      builder.type<right>().property<&right::b>("b").method<&right::read>("read").commit().ok());
  const auto generation = builder.build().value();
  const auto type = generation.resolve<both>();
  const auto bases = type.bases();
  REQUIRE(bases.size() == 2);
  CHECK(bases[0].same_context_type(generation.resolve<left>()));
  CHECK(bases[1].same_context_type(generation.resolve<right>()));
  both object;
  const auto host = meta::make_any_ref(type, object);
  CHECK(type.find_property("a").get_ref(host).data() == &object.a);
  CHECK(type.find_property("b").get_ref(host.as_const()).data() == &object.b);
  CHECK(bases[1].find_property("b").get_ref(host).data() == &object.b);
  REQUIRE(type.properties().size() == 2);
  CHECK(type.properties()[0].get_ref(host).data() == &object.a);
  CHECK(type.properties()[1].get_ref(host).data() == &object.b);
  CHECK(type.methods().empty());
  CHECK_FALSE(type.find_overloads("read"));
  auto from_right = bases[1].find_overloads("read").invoke(host.as_const());
  REQUIRE(from_right.try_cast<const int>());
  CHECK(*from_right.try_cast<const int>() == 5);
}

TEST_CASE("虚基类成员按登记顺序枚举，位置与按名查询一致", "[meta][registry]") {
  namespace meta = caors::meta;
  struct root {
    int z = 7;
    int a = 3;
    int read() const { return z; }
  };
  struct leaf : virtual root {};
  meta::registry_builder builder;
  REQUIRE(builder.type<root>()
              .property<&root::z>("z")
              .property<&root::a>("a")
              .method<&root::read>("read")
              .commit()
              .ok());
  REQUIRE(builder.type<leaf>().base<root>().commit().ok());
  const auto generation = builder.build().value();
  const auto type = generation.resolve<leaf>();
  leaf object;
  const auto host = meta::make_any_ref(type, object);
  CHECK(type.declared().properties().empty());
  const auto fields = type.properties();
  REQUIRE(fields.size() == 2);
  CHECK(fields[0].name() == "z");
  CHECK(fields[1].name() == "a");
  CHECK(fields[0].get_ref(host).data() == &object.z);
  CHECK(fields[1].get_ref(host).data() == type.find_property("a").get_ref(host).data());
  auto result = type.methods().at(0).single().invoke(host.as_const());
  REQUIRE(result.try_cast<const int>());
  CHECK(*result.try_cast<const int>() == 7);
}

TEST_CASE("冻结拒绝同一祖先的多条反射路径，包括虚菱形", "[meta][registry]") {
  namespace meta = caors::meta;
  struct root {};
  struct left : root {};
  struct right : root {};
  struct diamond : left, right {};
  struct vleft : virtual root {};
  struct vright : virtual root {};
  struct vdiamond : vleft, vright {};
  meta::registry_builder builder;
  REQUIRE(builder.type<root>().commit().ok());
  auto register_diamond = [&]<typename L, typename R, typename D>() {
    REQUIRE(builder.type<L>().template base<root>().commit().ok());
    REQUIRE(builder.type<R>().template base<root>().commit().ok());
    REQUIRE(builder.type<D>().template base<L>().template base<R>().commit().ok());
    for (int attempt = 0; attempt < 2; ++attempt) {
      const auto result = builder.build();
      REQUIRE_FALSE(result);
      CHECK(result.error().cause == meta::registration_errc::inconsistent_type);
      CHECK(result.error().target == caors::type_id_of<D>());
      CHECK(result.error().related == caors::type_id_of<root>());
    }
  };
  SECTION("普通菱形") { register_diamond.operator()<left, right, diamond>(); }
  SECTION("虚菱形") { register_diamond.operator()<vleft, vright, vdiamond>(); }
  SECTION("重复直接基类在登记时拒绝") {
    CHECK(builder.type<left>().base<root>().base<root>().commit() ==
          meta::registration_errc::duplicate_component);
  }
}

TEST_CASE("多层分叉的基类转换保留共享前缀，独立分支同名方法不按深度选取", "[meta][registry]") {
  namespace meta = caors::meta;
  struct left {
    int a = 3;
    int read() const { return a; }
  };
  struct right {
    int b = 7;
    int read() const { return b; }
  };
  struct branch : right {};
  struct forked : left, branch {};
  struct prefix {
    int guard = 99;
  };
  struct leaf : prefix, forked {};

  meta::registry_builder builder;
  REQUIRE(builder.type<leaf>().base<forked>().commit().ok());
  REQUIRE(builder.type<forked>().base<left>().base<branch>().commit().ok());
  REQUIRE(builder.type<branch>().base<right>().commit().ok());
  REQUIRE(builder.type<left>().property<&left::a>("a").method<&left::read>("read").commit().ok());
  REQUIRE(
      builder.type<right>().property<&right::b>("b").method<&right::read>("read").commit().ok());
  const auto generation = builder.build().value();
  const auto type = generation.resolve<leaf>();
  leaf object;
  const auto host = meta::make_any_ref(type, object);
  CHECK(type.find_property("a").get_ref(host).data() == &object.a);
  CHECK(type.find_property("b").get_ref(host).data() == &object.b);
  CHECK_FALSE(type.find_overloads("read"));
  auto selected = generation.resolve<branch>().find_overloads("read").invoke(host.as_const());
  REQUIRE(selected.try_cast<const int>());
  CHECK(*selected.try_cast<const int>() == 7);
}
