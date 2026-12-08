// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：meta_type_registry_meta_type_global_registry_checks_parent_relationship_test.cpp

#include "caors/memory/tracking.h"
#include "caors/meta/error.h"
#include "caors/meta/property_accessor.h"
#include "caors/meta/registry_builder.h"
#include "meta_type_registry_test_support.h"

#include <memory>
#include <type_traits>

namespace {

struct overlay_base_type {};
struct overlay_child_type : overlay_base_type {};
struct overlay_validate_type {};
struct overlay_validate_late_type {};
struct overlay_explicit_freeze_type {};
struct overlay_explicit_freeze_late_type {};
struct overlay_reflected_type {
  int value = 0;
  [[nodiscard]] int get_value() const { return value; }
};
} // namespace

using namespace caors::tests::meta_type_registry;

static_assert(std::is_nothrow_copy_constructible_v<caors::meta::type>);
static_assert(std::is_nothrow_move_constructible_v<caors::meta::type>);
static_assert(std::is_nothrow_copy_constructible_v<caors::meta::property>);
static_assert(std::is_nothrow_move_constructible_v<caors::meta::property>);
static_assert(std::is_nothrow_copy_constructible_v<caors::meta::method>);
static_assert(std::is_nothrow_move_constructible_v<caors::meta::method>);
static_assert(std::is_nothrow_copy_constructible_v<caors::meta::overload_set>);
static_assert(std::is_nothrow_move_constructible_v<caors::meta::overload_set>);
static_assert(std::is_nothrow_copy_constructible_v<caors::meta::property_accessor>);
static_assert(std::is_nothrow_move_constructible_v<caors::meta::property_accessor>);

TEST_CASE("meta type - global registry checks parent relationship", "[meta]") {
  caors::meta::registry test_registry;
  REQUIRE(caors::meta::registration::type_<relation_parent_type>(test_registry,
                                                           "caors.test.type.relation_parent")
              .commit() == caors::error{});
  const auto parent = test_registry.find_type("caors.test.type.relation_parent");
  REQUIRE(parent);

  REQUIRE(caors::meta::registration::type_<relation_child_type>(test_registry,
                                                          "caors.test.type.relation_child")
              .parent(parent.id())
              .commit() == caors::error{});
  const auto child = test_registry.find_type("caors.test.type.relation_child");
  REQUIRE(child);

  CHECK(test_registry.contains(parent.id()));
  CHECK(test_registry.contains(child.id()));
  CHECK(test_registry.is_a(child.id(), child.id()));
  CHECK(test_registry.is_a(child.id(), parent.id()));
  CHECK_FALSE(test_registry.is_a(parent.id(), child.id()));
  const auto bases = child.bases();
  REQUIRE(bases.size() == 1);
  CHECK(bases.front().id() == parent.id());
}

// 原测试文件：meta_type_registry_meta_type_global_registry_finds_types_by_c_type_test.cpp

#include "meta_type_registry_test_support.h"

using namespace caors::tests::meta_type_registry;
TEST_CASE("meta type - global registry finds types by C++ type", "[meta]") {
  caors::meta::registry test_registry;
  REQUIRE(caors::meta::registration::type_<cpp_sample_type>(test_registry, "caors.test.type.cpp_sample")
              .commit() == caors::error{});

  auto type = test_registry.find_type<cpp_sample_type>();
  REQUIRE(type);
  CHECK(type.name() == "caors.test.type.cpp_sample");
  CHECK(caors::type_id_of<cpp_sample_type>() == type.id());
  CHECK(test_registry.find_type<const cpp_sample_type&>().same_context_type(type));
  CHECK_FALSE(test_registry.find_type<void>());
}

// 原测试文件：meta_type_registry_meta_type_global_registry_finds_types_by_stable_guid_test.cpp

#include "meta_type_registry_test_support.h"

using namespace caors::tests::meta_type_registry;
TEST_CASE("meta type - global registry finds types by stable guid", "[meta]") {
  caors::meta::registry test_registry;
  const auto guid = caors::guid::parse("7b458821-d56a-4133-a5a6-90a8661ee474");
  REQUIRE(guid.has_value());

  REQUIRE(caors::meta::registration::type_<guid_parent_type>(test_registry, "caors.test.type.guid_parent")
              .guid(*guid)
              .commit() == caors::error{});

  auto type = test_registry.find_type(*guid);
  REQUIRE(type);
  CHECK(type.name() == "caors.test.type.guid_parent");
  CHECK(type.guid() == *guid);
}

// 原测试文件：meta_type_registry_meta_type_global_registry_registers_and_finds_types_test.cpp

#include "meta_type_registry_test_support.h"

using namespace caors::tests::meta_type_registry;
TEST_CASE("meta type - global registry registers and finds types", "[meta]") {
  caors::meta::registry test_registry;
  CHECK(caors::meta::registration::type_<registry_parent_type>(test_registry,
                                                         "caors.test.type.registry_parent")
            .commit() == caors::error{});
  CHECK(caors::meta::registration::type_<registry_parent_type>(test_registry,
                                                         "caors.test.type.registry_parent")
            .commit() == caors::meta::registration_errc::duplicate_id);

  auto type = test_registry.find_type("caors.test.type.registry_parent");
  REQUIRE(type);
  CHECK(type.id());
  CHECK(type.name() == "caors.test.type.registry_parent");
  const caors::any value = caors::meta::make_any(type);
  REQUIRE(value.valid());
  CHECK(value.size() == sizeof(registry_parent_type));
  CHECK(value.alignment() == alignof(registry_parent_type));

  auto by_name = test_registry.find_type("caors.test.type.registry_parent");
  REQUIRE(by_name);
  CHECK(by_name.id() == type.id());
}

// 原测试文件：meta_type_registry_meta_type_global_registry_reports_registration_errors_test.cpp

#include "meta_type_registry_test_support.h"

using namespace caors::tests::meta_type_registry;
TEST_CASE("meta type - global registry reports registration errors", "[meta]") {
  caors::meta::registry test_registry;
  CHECK(caors::meta::registration::type_<error_child_type>(test_registry,
                                                     "caors.test.type.missing_parent_child")
            .parent(caors::type_id{std::numeric_limits<std::uint64_t>::max()})
            .commit() == caors::meta::registration_errc::missing_parent);
  CHECK_FALSE(test_registry.find_type<error_child_type>());

  REQUIRE(
      caors::meta::registration::type_<error_parent_type>(test_registry, "caors.test.type.error_parent")
          .commit() == caors::error{});

  CHECK(caors::meta::registration::type_<error_child_type>(test_registry, "caors.test.type.error_parent")
            .commit() == caors::meta::registration_errc::duplicate_name);

  const auto guid = caors::guid::parse("c9e7a3da-2cc0-4048-97ef-d9327f71b09e");
  REQUIRE(guid.has_value());
  REQUIRE(caors::meta::registration::type_<duplicate_guid_owner_type>(test_registry,
                                                                "caors.test.type.guid_owner")
              .guid(*guid)
              .commit() == caors::error{});

  CHECK(caors::meta::registration::type_<duplicate_guid_type>(test_registry,
                                                        "caors.test.type.duplicate_guid")
            .guid(*guid)
            .commit() == caors::meta::registration_errc::duplicate_guid);
  CHECK_FALSE(test_registry.find_type<duplicate_guid_type>());
}

TEST_CASE("冻结注册表切换时旧视图仍借用原来的注册结果", "[meta][registry]") {
  using namespace caors;
  constexpr auto id = guid::literal("a4928679-91a0-4698-9c49-a94f0b29e741");
  meta::registry_builder first;
  REQUIRE_FALSE(first.type<overlay_reflected_type>(id)
                    .property<&overlay_reflected_type::value>("old_value")
                    .commit());
  const auto old_owner = first.build().value();
  auto active = old_owner;
  const auto old_type = active.resolve<overlay_reflected_type>();
  const auto old_property = old_type.find_property("old_value");
  const auto accessor = meta::compile_property_accessor(old_property);
  overlay_reflected_type object{42};

  meta::registry_builder invalid;
  REQUIRE_FALSE(invalid.type<overlay_child_type>(id).base<overlay_base_type>().commit());
  const auto failed = invalid.build();
  REQUIRE_FALSE(failed);
  CHECK(failed.error().cause == meta::registration_errc::missing_parent);
  CHECK(active.owns(old_type));

  meta::registry_builder next;
  REQUIRE_FALSE(next.type<overlay_reflected_type>(id)
                    .property<&overlay_reflected_type::value>("new_value")
                    .commit());
  active = next.build().value();
  CHECK_FALSE(active.owns(old_type));
  CHECK(old_owner.owns(old_type));
  const auto new_type = active.resolve<overlay_reflected_type>();
  CHECK(new_type.find_property("new_value"));
  CHECK_FALSE(new_type.find_property("old_value"));
  CHECK_FALSE(old_type.find_property("new_value"));
  REQUIRE(accessor.get_ref(&object).try_get<int>() == &object.value);
}

TEST_CASE("meta registry 内部资源可注入并在销毁时释放外层状态") {
  caors::tracking_resource tracking{&caors::memory::default_resource()};
  {
    caors::meta::registry registry{caors::meta::registry_options{
        .internal_resource = &tracking,
    }};
    const caors::memory_statistics baseline = tracking.statistics();

    REQUIRE_FALSE(caors::meta::registration::type_<overlay_reflected_type>(
                      registry, "caors.test.meta.memory_domain_baseline")
                      .property("value", &overlay_reflected_type::value)
                      .method("get_value", &overlay_reflected_type::get_value)
                      .commit());

    const caors::memory_statistics live = tracking.statistics();
    CHECK(live.allocation_count > baseline.allocation_count);
    CHECK(live.bytes_in_use > baseline.bytes_in_use);
  }

  const caors::memory_statistics released = tracking.statistics();
  CHECK(released.deallocation_count == released.allocation_count);
  CHECK(released.bytes_deallocated == released.bytes_allocated);
  CHECK(released.bytes_in_use == 0);
}

TEST_CASE("显式注册表各自拥有登记数据和资源") {
  caors::meta::registry test_registry;
  caors::tracking_resource first_tracking{&caors::memory::default_resource()};
  caors::tracking_resource second_tracking{&caors::memory::default_resource()};
  {
    caors::meta::registry first{{.internal_resource = &first_tracking}};
    caors::meta::registry second{{.internal_resource = &second_tracking}};

    REQUIRE_FALSE(caors::meta::registration::type_<overlay_reflected_type>(
                      first, "caors.test.meta.isolated_registry")
                      .commit());
    CHECK(first.find_type<overlay_reflected_type>());
    CHECK_FALSE(second.find_type<overlay_reflected_type>());
    CHECK_FALSE(test_registry.find_type("caors.test.meta.isolated_registry"));
  }

  CHECK(first_tracking.statistics().bytes_in_use == 0);
  CHECK(second_tracking.statistics().bytes_in_use == 0);
}

TEST_CASE("构建器移交注册代后拒绝迟交，候选不延长主构建器寿命") {
  using namespace caors;
  constexpr auto id = guid::literal("a4928679-91a0-4698-9c49-a94f0b29e741");
  const auto closed = meta::registration_errc::invalid_argument;
  auto orphan = [id] {
    meta::registry_builder owner;
    return owner.type<overlay_reflected_type>(id);
  }();
  CHECK(orphan.property<&overlay_reflected_type::value>("value").commit() == closed);

  meta::registry_builder source;
  auto pending = source.type<overlay_reflected_type>(id);
  auto late = source.type<overlay_base_type>({});
  auto moved = std::move(pending);
  auto owner = std::move(source);
  CHECK_FALSE(source.build());
  CHECK(pending.commit() == closed);
  REQUIRE_FALSE(moved.commit());
  auto published = owner.build();
  REQUIRE(published);
  CHECK(published->resolve(caors::type_id_of<overlay_reflected_type>()));
  CHECK_FALSE(owner.build());
  CHECK(owner.type<overlay_child_type>({}).commit() == closed);
  CHECK(late.commit() == closed);
  CHECK_FALSE(published->resolve(caors::type_id_of<overlay_base_type>()));
}

TEST_CASE("已提交的派生类型保留到下一次冻结，可在缺失基类补齐后发布") {
  using namespace caors;
  meta::registry_builder builder;
  auto child = builder.type<overlay_child_type>({});
  child.base<overlay_base_type>();
  REQUIRE_FALSE(child.commit());
  CHECK(builder.type<overlay_child_type>({}).base<overlay_base_type>().commit() ==
        meta::registration_errc::duplicate_id);
  const auto failed = builder.build();
  REQUIRE_FALSE(failed);
  CHECK(failed.error().cause == meta::registration_errc::missing_parent);
  CHECK(failed.error().target == type_id_of<overlay_child_type>());
  CHECK(failed.error().related == type_id_of<overlay_base_type>());
  REQUIRE_FALSE(builder.type<overlay_base_type>({}).commit());
  auto registry = builder.build();
  REQUIRE(registry);
  const auto bases = registry->resolve<overlay_child_type>().bases();
  REQUIRE(bases.size() == 1);
  CHECK(bases.front().same_context_type(registry->resolve<overlay_base_type>()));
}

TEST_CASE("validate 校验注册表，之后仍可追加类型") {
  caors::meta::registry registry;

  REQUIRE_FALSE(
      caors::meta::registration::type_<overlay_validate_type>(registry, "caors.test.meta.validate")
          .commit());
  REQUIRE_FALSE(registry.validate());

  CHECK(registry.find_type<overlay_validate_type>());
  CHECK(registry.size() == 1);
  CHECK_FALSE(registry.frozen());
  CHECK_FALSE(caors::meta::registration::type_<overlay_validate_late_type>(
                  registry, "caors.test.meta.validate_late")
                  .commit());
}

TEST_CASE("meta registry 显式 freeze 拒绝后续写入") {
  caors::meta::registry registry{};

  REQUIRE_FALSE(caors::meta::registration::type_<overlay_explicit_freeze_type>(
                    registry, "caors.test.meta.explicit_freeze")
                    .commit());
  REQUIRE_FALSE(registry.freeze());
  CHECK(registry.frozen());
  CHECK_FALSE(registry.freeze());
  CHECK(registry.find_type<overlay_explicit_freeze_type>());
  CHECK(caors::meta::registration::type_<overlay_explicit_freeze_late_type>(
            registry, "caors.test.meta.explicit_freeze_late")
            .commit() == caors::error{caors::meta::registration_errc::frozen});

  CHECK(registry.size() == 1);
}
