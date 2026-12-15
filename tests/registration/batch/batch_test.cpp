// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/error.h"
#include "caors/meta/registration.h"
#include "caors/serialization/metadata.h"

#if defined(CAORS_OBJECT_FACTORY_H_) || defined(CAORS_OBJECT_REGISTRY_H_)
#error "普通注册入口不能引入旧 Object 工厂或注册适配器"
#endif

#include "caors/meta.h"
#include "caors/serialization.h"

#include <catch2/catch_all.hpp>
#if CAORS_HAS_EXCEPTIONS
#include "../../failing_resource.h"
#endif

namespace {

struct batch_actor {
  int id = 0;
};

enum class batch_state {
  idle,
  running,
};

struct batch_duplicate_type {
  int value = 0;
};

struct batch_after_failure_type {
  int value = 0;
};

struct batch_context_type {
  int value = 0;
};

enum class batch_context_enum {
  first,
};

enum class batch_duplicate_enum {
  first,
  second,
};

struct batch_after_enum_failure_type {
  int value = 0;
};

struct batch_lifecycle_first_type {
  int value = 0;
};

struct batch_lifecycle_duplicate_type {
  int old_value = 0;
  int new_value = 0;
};

struct batch_lifecycle_after_type {
  int value = 0;
};

struct batch_validate_duplicate_first_type {
  int value = 0;
};

struct batch_validate_duplicate_second_type {
  int value = 0;
};

struct batch_validate_existing_type {
  int value = 0;
};

struct batch_validate_after_existing_type {
  int value = 0;
};

} // namespace

TEST_CASE("registration batch - commits type and enum in order", "[registration]") {
  caors::meta::registry_builder test_registry_builder;
  auto batch = test_registry_builder.batch();

  batch.type<batch_actor>("caors.test.registration.batch.actor")
      .property<&batch_actor::id>("id")(caors::serialization::field{})
      .metadata(caors::serialization::record{});

  batch.type<batch_state>("caors.test.registration.batch.state")
      .value("idle", batch_state::idle)
      .value("running", batch_state::running);

  REQUIRE(batch.size() == 2);
  REQUIRE(batch.commit() == caors::error{});
  CHECK(batch.commit() == caors::error{});
  CHECK(batch.succeeded());
  CHECK_FALSE(batch.has_diagnostic());
  CHECK(batch.diagnostic() == nullptr);
  CHECK(batch.diagnostic_message().empty());

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type actor_type = test_registry.find_type<batch_actor>();
  REQUIRE(actor_type.valid());
  CHECK(actor_type.name() == caors::string_name{"caors.test.registration.batch.actor"});
  CHECK(static_cast<bool>(actor_type.find_property("id")));
  CHECK(actor_type.metadata().find<caors::serialization::record>());

  const caors::meta::type state_type = test_registry.find_type<batch_state>();
  REQUIRE(state_type.valid());
  auto values = state_type.capability<caors::meta::cap::enumeration>();
  REQUIRE(values);
  CHECK(values.entries().size() == 2);
  REQUIRE(values.find("running"));
  CHECK(values.find("running")->value == caors::meta::cap::enumeration_number{std::int64_t{1}});
}

TEST_CASE("registration batch - stops at first failed item and records diagnostic",
          "[registration]") {
  caors::meta::registry_builder test_registry_builder;
  REQUIRE(
      test_registry_builder.type<batch_duplicate_type>("caors.test.registration.batch.duplicate")
          .commit() == caors::error{});

  auto batch = test_registry_builder.batch();
  batch.type<batch_duplicate_type>("caors.test.registration.batch.duplicate");
  batch.type<batch_after_failure_type>("caors.test.registration.batch.after_failure");

  const caors::error status = batch.commit();
  REQUIRE(status.failed());
  CHECK(status == caors::meta::registration_errc::duplicate_id);

  const caors::meta::registration::batch_diagnostic* diagnostic = batch.diagnostic();
  REQUIRE(diagnostic != nullptr);
  CHECK(diagnostic->kind == caors::meta::registration::batch_item_kind::type);
  CHECK(diagnostic->index == 0);
  CHECK(diagnostic->id == caors::type_id_of<batch_duplicate_type>());
  CHECK(diagnostic->name == caors::string_name{"caors.test.registration.batch.duplicate"});
  CHECK(diagnostic->status == status);
  CHECK(batch.has_diagnostic());
  CHECK(batch.failed_kind() == caors::meta::registration::batch_item_kind::type);
  CHECK(batch.failed_index() == 0);
  CHECK(batch.failed_type_id() == caors::type_id_of<batch_duplicate_type>());
  CHECK(batch.failed_name() == caors::string_name{"caors.test.registration.batch.duplicate"});
  CHECK(batch.diagnostic_message() ==
        "registration batch failed at item 0: type caors.test.registration.batch.duplicate "
        "duplicate id");

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  CHECK_FALSE(test_registry.find_type<batch_after_failure_type>());
}

TEST_CASE("registration batch - records enum item failure and stops following items",
          "[registration]") {
  caors::meta::registry_builder test_registry_builder;
  auto batch = test_registry_builder.batch();
  batch.type<batch_duplicate_enum>("caors.test.registration.batch.duplicate_enum")
      .value("same", batch_duplicate_enum::first)
      .value("same", batch_duplicate_enum::second);
  batch.type<batch_after_enum_failure_type>("caors.test.registration.batch.after_enum_failure");

  const caors::error status = batch.commit();
  REQUIRE(status.failed());
  CHECK(status == caors::meta::registration_errc::duplicate_name);

  const caors::meta::registration::batch_diagnostic* diagnostic = batch.diagnostic();
  REQUIRE(diagnostic != nullptr);
  CHECK(diagnostic->kind == caors::meta::registration::batch_item_kind::enumeration);
  CHECK(diagnostic->index == 0);
  CHECK(diagnostic->id == caors::type_id_of<batch_duplicate_enum>());
  CHECK(diagnostic->name == caors::string_name{"caors.test.registration.batch.duplicate_enum"});
  CHECK(batch.diagnostic_message() ==
        "registration batch failed at item 0: enum caors.test.registration.batch.duplicate_enum "
        "duplicate name");

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  CHECK_FALSE(test_registry.find_type<batch_duplicate_enum>());
  CHECK_FALSE(test_registry.find_type<batch_after_enum_failure_type>());
}

TEST_CASE("registration batch - explicit context registers into local registry", "[registration]") {
  caors::meta::registry_builder test_registry_builder;
  caors::meta::registry_builder registry_builder;
  auto batch = registry_builder.batch();

  batch.type<batch_context_type>("caors.test.registration.batch.context_type")
      .property<&batch_context_type::value>("value");
  batch.type<batch_context_enum>("caors.test.registration.batch.context_enum")
      .value("first", batch_context_enum::first);

  REQUIRE(batch.commit() == caors::error{});

  const auto registry_owner = registry_builder.build().value();
  const auto& registry = *registry_owner;
  CHECK(registry.find_type<batch_context_type>().valid());
  CHECK(registry.find_type<batch_context_enum>().valid());
  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  CHECK_FALSE(test_registry.find_type<batch_context_type>());
  CHECK_FALSE(test_registry.find_type<batch_context_enum>());
}

TEST_CASE("registration batch - keeps prior commits when a later item fails", "[registration]") {
  caors::meta::registry_builder test_registry_builder;
  REQUIRE(
      test_registry_builder
          .type<batch_lifecycle_duplicate_type>("caors.test.registration.batch.lifecycle_duplicate")
          .property<&batch_lifecycle_duplicate_type::old_value>("old_value")
          .commit() == caors::error{});

  auto batch = test_registry_builder.batch();
  batch.type<batch_lifecycle_first_type>("caors.test.registration.batch.lifecycle_first")
      .property<&batch_lifecycle_first_type::value>("value");
  batch.type<batch_lifecycle_duplicate_type>("caors.test.registration.batch.lifecycle_duplicate")
      .property<&batch_lifecycle_duplicate_type::new_value>("new_value");
  batch.type<batch_lifecycle_after_type>("caors.test.registration.batch.lifecycle_after");

  const caors::error status = batch.commit();
  REQUIRE(status.failed());
  CHECK(status == caors::meta::registration_errc::duplicate_id);

  const caors::meta::registration::batch_diagnostic* diagnostic = batch.diagnostic();
  REQUIRE(diagnostic != nullptr);
  CHECK(diagnostic->kind == caors::meta::registration::batch_item_kind::type);
  CHECK(diagnostic->index == 1);

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type first_type = test_registry.find_type<batch_lifecycle_first_type>();
  REQUIRE(first_type.valid());
  CHECK(static_cast<bool>(first_type.find_property("value")));

  const caors::meta::type duplicate_type =
      test_registry.find_type<batch_lifecycle_duplicate_type>();
  REQUIRE(duplicate_type.valid());
  CHECK(static_cast<bool>(duplicate_type.find_property("old_value")));
  CHECK_FALSE(static_cast<bool>(duplicate_type.find_property("new_value")));

  CHECK_FALSE(test_registry.find_type<batch_lifecycle_after_type>());
}

TEST_CASE("registration batch - validate_all catches batch-local duplicates without commit",
          "[registration]") {
  caors::meta::registry_builder test_registry_builder;
  auto batch = test_registry_builder.batch();
  batch.type<batch_validate_duplicate_first_type>(
      "caors.test.registration.batch.validate_duplicate");
  batch.type<batch_validate_duplicate_second_type>(
      "caors.test.registration.batch.validate_duplicate");

  const caors::error status = batch.validate_all();
  REQUIRE(status.failed());
  CHECK(status == caors::meta::registration_errc::duplicate_name);
  CHECK(batch.failed_index() == 1);
  CHECK(batch.failed_kind() == caors::meta::registration::batch_item_kind::type);
  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  CHECK_FALSE(test_registry.find_type<batch_validate_duplicate_first_type>());
  CHECK_FALSE(test_registry.find_type<batch_validate_duplicate_second_type>());
}

TEST_CASE("registration batch - validate_all catches registry conflicts before partial commit",
          "[registration]") {
  caors::meta::registry_builder test_registry_builder;
  REQUIRE(test_registry_builder
              .type<batch_validate_existing_type>("caors.test.registration.batch.validate_existing")
              .commit() == caors::error{});

  auto batch = test_registry_builder.batch();
  batch.type<batch_validate_after_existing_type>(
      "caors.test.registration.batch.validate_after_existing");
  batch.type<batch_validate_existing_type>("caors.test.registration.batch.validate_existing");

  const caors::error status = batch.validate_all();
  REQUIRE(status.failed());
  CHECK(status == caors::meta::registration_errc::duplicate_id);
  CHECK(batch.failed_index() == 1);
  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  CHECK_FALSE(test_registry.find_type<batch_validate_after_existing_type>());
}

TEST_CASE("批次在构建器移动后继续向原代提交", "[registration][batch]") {
  caors::meta::registry_builder builder;
  auto batch = builder.batch();
  batch.type<batch_actor>("actor");
  auto moved = std::move(builder);
  batch.type<batch_state>("state").value("idle", batch_state::idle);
  REQUIRE(batch.commit().ok());
  auto generation = moved.build().value();
  CHECK(generation.resolve("actor"));
  CHECK(generation.resolve("state"));
}

namespace {
struct first_persistent {};
struct second_persistent {};
} // namespace

template <> struct caors::type_declaration_traits<first_persistent> {
  static constexpr caors::type_declaration value{
      .stable_id = caors::stable_type_id::literal("b013da61-2ee8-4d10-b484-906548886833")};
};
template <>
struct caors::type_declaration_traits<second_persistent>
    : caors::type_declaration_traits<first_persistent> {};

TEST_CASE("批次预检在提交前定位重复的持久身份", "[registration][batch]") {
  caors::meta::registry_builder builder;
  auto batch = builder.batch();
  batch.type<first_persistent>("first");
  batch.type<second_persistent>("second");
  CHECK(batch.validate_all() == caors::meta::registration_errc::duplicate_guid);
  CHECK(batch.failed_index() == 1);
  auto owner = builder.build().value();
  CHECK((*owner).size() == 0);
}

TEST_CASE("成员代理不能因草稿赋值而改写另一份声明", "[registration][batch]") {
  using draft = caors::meta::registry_builder::type_registration<batch_actor>;
  CHECK(std::is_move_constructible_v<draft>);
  CHECK_FALSE(std::is_move_assignable_v<draft>);
}

#if CAORS_HAS_EXCEPTIONS
TEST_CASE("批次分配失败后从中断项重试并保留此前成功项", "[registration][batch]") {
  std::size_t count = 0;
  for (std::size_t step = 0; step <= count; ++step) {
    CAPTURE(step);
    caors::tests::failing_resource resource;
    {
      caors::meta::registry_builder builder{caors::meta::registry_options{&resource}};
      auto batch = builder.batch();
      batch.type<batch_actor>("actor");
      batch.type<first_persistent>("first");
      const auto start = resource.allocations;
      if (step) {
        resource.fail_at = start + step;
        REQUIRE_THROWS_AS(batch.commit(), std::bad_alloc);
        CHECK_FALSE(batch.succeeded());
        CHECK(batch.has_diagnostic());
        REQUIRE(batch.validate_all().ok());
      }
      REQUIRE(batch.commit().ok());
      if (!step) {
        count = resource.allocations - start;
        REQUIRE(count > 0);
      }
      CHECK_FALSE(batch.has_diagnostic());
      REQUIRE(batch.commit().ok());
      auto owner = builder.build().value();
      REQUIRE((*owner).size() == 2);
      CHECK(owner.resolve("actor"));
      CHECK(owner.resolve("first"));
    }
    CHECK(resource.bytes_in_use == 0);
  }
}
#endif

TEST_CASE("成功提交后追加的声明仍须预检和提交", "[registration][batch]") {
  caors::meta::registry_builder builder;
  auto batch = builder.batch();
  batch.type<batch_actor>("actor");
  REQUIRE(batch.commit().ok());
  batch.type<batch_context_type>("context");
  REQUIRE(batch.validate_all().ok());
  REQUIRE(batch.commit().ok());
  auto owner = builder.build().value();
  CHECK((*owner).size() == 2);
}
