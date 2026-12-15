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
  caors::meta::registry_builder test_registry_builder;
  REQUIRE(test_registry_builder.type<relation_parent_type>("caors.test.type.relation_parent")
              .commit() == caors::error{});
  REQUIRE(test_registry_builder.type<relation_child_type>("caors.test.type.relation_child")
              .base(caors::type_id_of<relation_parent_type>())
              .commit() == caors::error{});
  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const auto parent = test_registry.find_type("caors.test.type.relation_parent");
  REQUIRE(parent);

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
  caors::meta::registry_builder test_registry_builder;
  REQUIRE(test_registry_builder.type<cpp_sample_type>("caors.test.type.cpp_sample").commit() ==
          caors::error{});

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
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
  caors::meta::registry_builder test_registry_builder;
  const auto guid = caors::guid::parse("7b458821-d56a-4133-a5a6-90a8661ee474");
  REQUIRE(guid.has_value());

  REQUIRE(test_registry_builder
              .type<guid_parent_type>(caors::stable_type_id{*guid}, "caors.test.type.guid_parent")
              .commit() == caors::error{});

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  auto type = test_registry.find_type(caors::stable_type_id{*guid});
  REQUIRE(type);
  CHECK(type.name() == "caors.test.type.guid_parent");
  CHECK(type.stable_id().value() == *guid);
}

// 原测试文件：meta_type_registry_meta_type_global_registry_registers_and_finds_types_test.cpp

#include "meta_type_registry_test_support.h"

using namespace caors::tests::meta_type_registry;
TEST_CASE("meta type - global registry registers and finds types", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  CHECK(test_registry_builder.type<registry_parent_type>("caors.test.type.registry_parent")
            .commit() == caors::error{});
  CHECK(test_registry_builder.type<registry_parent_type>("caors.test.type.registry_parent")
            .commit() == caors::meta::registration_errc::duplicate_id);

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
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
  caors::meta::registry_builder test_registry_builder;
  caors::meta::registry_builder missing;
  REQUIRE(missing.type<error_child_type>("caors.test.type.missing_parent_child")
              .base(caors::type_id{std::numeric_limits<std::uint64_t>::max()})
              .commit()
              .ok());
  auto failed = missing.build();
  REQUIRE_FALSE(failed);
  CHECK(failed.error().cause == caors::meta::registration_errc::missing_parent);

  REQUIRE(test_registry_builder.type<error_parent_type>("caors.test.type.error_parent").commit() ==
          caors::error{});

  CHECK(test_registry_builder.type<error_child_type>("caors.test.type.error_parent").commit() ==
        caors::meta::registration_errc::duplicate_name);

  const auto guid = caors::guid::parse("c9e7a3da-2cc0-4048-97ef-d9327f71b09e");
  REQUIRE(guid.has_value());
  REQUIRE(test_registry_builder
              .type<duplicate_guid_owner_type>(caors::stable_type_id{*guid},
                                               "caors.test.type.guid_owner")
              .commit() == caors::error{});

  CHECK(
      test_registry_builder
          .type<duplicate_guid_type>(caors::stable_type_id{*guid}, "caors.test.type.duplicate_guid")
          .commit() == caors::meta::registration_errc::duplicate_guid);
  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  CHECK_FALSE(test_registry.find_type<error_child_type>());
  CHECK_FALSE(test_registry.find_type<duplicate_guid_type>());
}

TEST_CASE("冻结注册表切换时旧视图仍借用原来的注册结果", "[meta][registry]") {
  using namespace caors;
  constexpr auto id = guid::literal("a4928679-91a0-4698-9c49-a94f0b29e741");
  meta::registry_builder first;
  REQUIRE(first.type<overlay_reflected_type>(caors::stable_type_id{id})
              .property<&overlay_reflected_type::value>("old_value")
              .commit()
              .ok());
  const auto old_owner = first.build().value();
  auto active = old_owner;
  const auto old_type = active.resolve<overlay_reflected_type>();
  const auto old_property = old_type.find_property("old_value");
  const auto accessor = meta::compile_property_accessor(old_property);
  overlay_reflected_type object{42};

  meta::registry_builder invalid;
  REQUIRE(invalid.type<overlay_child_type>(caors::stable_type_id{id})
              .base<overlay_base_type>()
              .commit()
              .ok());
  const auto failed = invalid.build();
  REQUIRE_FALSE(failed);
  CHECK(failed.error().cause == meta::registration_errc::missing_parent);
  CHECK(active.owns(old_type));

  meta::registry_builder next;
  REQUIRE(next.type<overlay_reflected_type>(caors::stable_type_id{id})
              .property<&overlay_reflected_type::value>("new_value")
              .commit()
              .ok());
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
  caors::tracking_resource tracking{&caors::default_resource()};
  {
    caors::meta::registry_builder registry_builder{caors::meta::registry_options{
        .internal_resource = &tracking,
    }};
    const caors::memory_statistics baseline = tracking.statistics();

    REQUIRE(registry_builder.type<overlay_reflected_type>("caors.test.meta.memory_domain_baseline")
                .property<&overlay_reflected_type::value>("value")
                .method<&overlay_reflected_type::get_value>("get_value")
                .commit()
                .ok());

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
  caors::meta::registry_builder test_registry_builder;
  caors::tracking_resource first_tracking{&caors::default_resource()};
  caors::tracking_resource second_tracking{&caors::default_resource()};
  {
    caors::meta::registry_builder first_builder{{.internal_resource = &first_tracking}};
    caors::meta::registry_builder second_builder{{.internal_resource = &second_tracking}};

    REQUIRE(first_builder.type<overlay_reflected_type>("caors.test.meta.isolated_registry")
                .commit()
                .ok());
    const auto first_owner = first_builder.build().value();
    const auto& first = *first_owner;
    CHECK(first.find_type<overlay_reflected_type>());
    const auto second_owner = second_builder.build().value();
    const auto& second = *second_owner;
    CHECK_FALSE(second.find_type<overlay_reflected_type>());
    const auto test_registry_owner = test_registry_builder.build().value();
    const auto& test_registry = *test_registry_owner;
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
    return owner.type<overlay_reflected_type>(caors::stable_type_id{id});
  }();
  CHECK(orphan.property<&overlay_reflected_type::value>("value").commit() == closed);

  meta::registry_builder source;
  auto pending = source.type<overlay_reflected_type>(caors::stable_type_id{id});
  auto late = source.type<overlay_base_type>();
  auto moved = std::move(pending);
  auto owner = std::move(source);
  CHECK_FALSE(source.build());
  CHECK(pending.commit() == closed);
  REQUIRE(moved.commit().ok());
  auto published = owner.build();
  REQUIRE(published);
  CHECK(published->resolve(caors::type_id_of<overlay_reflected_type>()));
  CHECK_FALSE(owner.build());
  CHECK(owner.type<overlay_child_type>().commit() == closed);
  CHECK(late.commit() == closed);
  CHECK_FALSE(published->resolve(caors::type_id_of<overlay_base_type>()));
}

TEST_CASE("已提交的派生类型保留到下一次冻结，可在缺失基类补齐后发布") {
  using namespace caors;
  meta::registry_builder builder;
  auto child = builder.type<overlay_child_type>();
  child.base<overlay_base_type>();
  REQUIRE(child.commit().ok());
  CHECK(builder.type<overlay_child_type>().base<overlay_base_type>().commit() ==
        meta::registration_errc::duplicate_id);
  const auto failed = builder.build();
  REQUIRE_FALSE(failed);
  CHECK(failed.error().cause == meta::registration_errc::missing_parent);
  CHECK(failed.error().target == type_id_of<overlay_child_type>());
  CHECK(failed.error().related == type_id_of<overlay_base_type>());
  REQUIRE(builder.type<overlay_base_type>().commit().ok());
  auto registry = builder.build();
  REQUIRE(registry);
  const auto bases = registry->resolve<overlay_child_type>().bases();
  REQUIRE(bases.size() == 1);
  CHECK(bases.front().same_context_type(registry->resolve<overlay_base_type>()));
}

TEST_CASE("声明预检后仍可追加类型，发布后拒绝写入", "[meta][registry]") {
  using namespace caors;
  meta::registry_builder builder;
  auto draft = builder.type<overlay_validate_type>("caors.test.meta.validate");
  REQUIRE(draft.validate().ok());
  REQUIRE(draft.commit().ok());
  REQUIRE(builder.type<overlay_validate_late_type>("caors.test.meta.validate_late").commit().ok());
  auto owner = builder.build().value();
  CHECK(owner.resolve(type_id_of<overlay_validate_type>()));
  CHECK(owner.resolve(type_id_of<overlay_validate_late_type>()));
  CHECK((*owner).size() == 2);
  CHECK((*owner).frozen());
}

TEST_CASE("已发布注册代不接受第二次构建或延迟提交", "[meta][registry]") {
  using namespace caors;
  meta::registry_builder builder;
  auto late = builder.type<overlay_explicit_freeze_late_type>();
  REQUIRE(builder.type<overlay_explicit_freeze_type>().commit().ok());
  const auto owner = builder.build().value();
  CHECK_FALSE(builder.build());
  CHECK(late.commit() == meta::registration_errc::invalid_argument);
  CHECK(owner.resolve(type_id_of<overlay_explicit_freeze_type>()));
  CHECK_FALSE(owner.resolve(type_id_of<overlay_explicit_freeze_late_type>()));
  CHECK(owner.types().size() == 1);
}
