// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：value_any_copies_deeply_and_rejects_mismatched_writes_test.cpp

#include "caors/base/config.h"
#include "caors/meta/cap/sequence.h"
#include "caors/meta/registry_builder.h"
#include "meta_value_test_common.h"

using namespace caors::tests::meta_value;

static_assert(!std::is_copy_constructible_v<caors::any>);
static_assert(!std::is_copy_assignable_v<caors::any>);

namespace {
struct fixed_value {
  fixed_value(caors::memory_resource* payload, int& destroyed)
      : payload(payload), destroyed(destroyed) {}
  fixed_value(const fixed_value&) = delete;
  fixed_value(fixed_value&&) = delete;
  ~fixed_value() { ++destroyed; }

  caors::memory_resource* payload;
  int& destroyed;
};
} // namespace

TEST_CASE("make_any 在最终地址构造对象并区分存储资源和业务指针", "[meta]") {
  caors::tracking_resource storage(&caors::default_resource());
  caors::tracking_resource payload(&caors::default_resource());
  int destroyed = 0;
  {
    auto first = caors::meta::make_any<fixed_value>(&payload, destroyed);
    auto second =
        caors::meta::make_any<fixed_value>(std::allocator_arg, &storage, &payload, destroyed);
    REQUIRE(first.try_cast<fixed_value>());
    CHECK(first.try_cast<fixed_value>()->payload == &payload);
    auto* address = second.try_cast<fixed_value>();
    REQUIRE(address);
    CHECK(address->payload == &payload);
    auto moved = std::move(second);
    CHECK(moved.try_cast<fixed_value>() == address);
    CHECK(storage.statistics().bytes_in_use > 0);
    CHECK(payload.statistics().allocation_count == 0);
  }
  CHECK(destroyed == 2);
  CHECK(storage.statistics().bytes_in_use == 0);
}

#if CAORS_HAS_EXCEPTIONS
TEST_CASE("make_any 构造失败时回收已分配的存储", "[meta]") {
  struct failed_value {
    explicit failed_value(int code) {
      if (code != 0)
        throw code;
    }
    failed_value(failed_value&&) = delete;
    ~failed_value() {}
  };
  caors::tracking_resource storage;
  CHECK_THROWS_AS(caors::meta::make_any<failed_value>(std::allocator_arg, &storage, 7), int);
  CHECK(storage.statistics().allocation_count == 1);
  CHECK(storage.statistics().bytes_in_use == 0);
  auto recovered = caors::meta::make_any<failed_value>(std::allocator_arg, &storage, 0);
  REQUIRE(recovered.try_cast<failed_value>());
  recovered.reset();
  CHECK(storage.statistics().bytes_in_use == 0);
}
#endif

TEST_CASE("make_any 向 PMR 容器传递指定资源", "[meta]") {
  caors::tracking_resource storage(&caors::default_resource());
  auto owned = caors::meta::make_any<std::pmr::vector<int>>(std::allocator_arg, &storage, 32, 7);
  auto* values = owned.try_cast<std::pmr::vector<int>>();
  REQUIRE(values);
  CHECK(values->get_allocator().resource() == &storage);
  CHECK(values->size() == 32);
  CHECK(values->back() == 7);
  owned.reset();
  CHECK(storage.statistics().bytes_in_use == 0);
}

TEST_CASE("meta any - copies deeply and rejects mismatched writes", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  require_value_test_meta(test_registry_builder);

  caors::any stored = caors::meta::make_any<int>(7);
  caors::any copied = stored.clone();

  REQUIRE(stored.try_set(8));
  REQUIRE(copied.try_cast<const int>() != nullptr);
  CHECK(*copied.try_cast<const int>() == 7);
  CHECK(*stored.try_cast<const int>() == 8);

  float other = 1.0F;
  CHECK_FALSE(stored.matches_type<float>());
  CHECK_FALSE(stored.try_set(caors::meta::make_any<float>(other)));
  CHECK(*stored.try_cast<const int>() == 8);

  caors::any moved = std::move(stored);
  CHECK(moved.valid());
  CHECK_FALSE(stored.valid());
  CHECK(*moved.try_cast<const int>() == 8);
}

// 原测试文件：value_any_default_construction_can_use_memory_resource_test.cpp

#include "meta_value_test_common.h"

using namespace caors::tests::meta_value;

TEST_CASE("meta any - default construction can use memory resource", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  require_value_test_meta(test_registry_builder);

  caors::tracking_resource tracking(&caors::default_resource());
  caors::any stored = caors::meta::make_any(std::allocator_arg, &tracking,
                                            caors::meta::resolve<any_resource_value>());

  REQUIRE(stored.valid());
  REQUIRE(stored.try_cast<const any_resource_value>() != nullptr);
  CHECK(stored.try_cast<const any_resource_value>()->value == 17);
  CHECK(tracking.statistics().allocation_count == 0);
  stored.reset();
  CHECK(tracking.statistics().bytes_in_use == 0);
}

// 原测试文件：value_any_default_constructs_small_trivial_values_inline_test.cpp

#include "meta_value_test_common.h"

using namespace caors::tests::meta_value;

TEST_CASE("meta any - default constructs small trivial values inline", "[meta]") {
  tracked_small_trivial::allocation_count = 0;
  tracked_small_trivial::deallocation_count = 0;

  caors::any stored = caors::meta::make_any(caors::meta::resolve<tracked_small_trivial>());

  REQUIRE(stored.valid());
  REQUIRE(stored.try_cast<const tracked_small_trivial>() != nullptr);
  CHECK(stored.try_cast<const tracked_small_trivial>()->value == 0);
  CHECK(tracked_small_trivial::allocation_count == 0);

  stored.reset();
  CHECK(tracked_small_trivial::allocation_count == 0);
  CHECK(tracked_small_trivial::deallocation_count == 0);
}

// 原测试文件：value_any_fields_expose_copied_runtime_values_test.cpp

#include "meta_value_test_common.h"

using namespace caors::tests::meta_value;

TEST_CASE("meta any - fields expose copied runtime values", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  require_value_test_meta(test_registry_builder);

  REQUIRE(
      test_registry_builder.type<reflected_value_holder>("caors.test.meta.value_reflected_holder")
          .property<&reflected_value_holder::value>("value")
          .property<&reflected_value_holder::readonly>("readonly")
          .commit() == caors::error{});

  reflected_value_holder holder{1, 7};
  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::property value =
      require_reflected_field(test_registry, "caors.test.meta.value_reflected_holder", "value");
  const caors::meta::property readonly =
      require_reflected_field(test_registry, "caors.test.meta.value_reflected_holder", "readonly");

  caors::any copied = value.get_any(caors::meta::make_any_ref(value.get_declaring_type(), holder));
  CHECK(copied.valid());
  CHECK(copied.matches_type<int>());
  REQUIRE(copied.try_cast<const int>() != nullptr);
  CHECK(*copied.try_cast<const int>() == 1);

  CHECK(copied.try_set(10));
  CHECK(*copied.try_cast<const int>() == 10);
  CHECK(holder.value == 1);

  CHECK(value.try_set_any(caors::meta::make_any_ref(value.get_declaring_type(), holder), copied));
  CHECK(holder.value == 10);

  caors::any mismatch = caors::meta::make_any<float>(2.0F);
  CHECK_FALSE(
      value.try_set_any(caors::meta::make_any_ref(value.get_declaring_type(), holder), mismatch));
  CHECK(holder.value == 10);

  caors::any readonly_value =
      readonly.get_any(caors::meta::make_any_ref(value.get_declaring_type(), holder));
  CHECK(readonly_value.valid());
  REQUIRE(readonly_value.try_cast<const int>() != nullptr);
  CHECK(*readonly_value.try_cast<const int>() == 7);
  CHECK(readonly_value.try_set(8));
  CHECK(*readonly_value.try_cast<const int>() == 8);
  CHECK_FALSE(readonly.try_set_any(caors::meta::make_any_ref(value.get_declaring_type(), holder),
                                   readonly_value));
  CHECK(holder.readonly == 7);
}

// 原测试文件：value_any_keeps_large_trivial_values_on_heap_test.cpp

#include "meta_value_test_common.h"

using namespace caors::tests::meta_value;

TEST_CASE("meta any - keeps large trivial values on heap", "[meta]") {
  caors::tracking_resource tracking;
  tracked_large_trivial source{};
  source.value = 64;
  auto stored = caors::meta::make_any<tracked_large_trivial>(std::allocator_arg, &tracking, source);
  REQUIRE(stored);
  REQUIRE(stored.try_cast<const tracked_large_trivial>());
  CHECK(stored.try_cast<const tracked_large_trivial>()->value == 64);
  CHECK(tracking.statistics().allocation_count == 1);
  const auto* address = stored.data();
  auto moved = std::move(stored);
  CHECK(moved.data() == address);
  {
    auto copied = moved.clone(&tracking);
    REQUIRE(copied.try_cast<const tracked_large_trivial>());
    CHECK(copied.try_cast<const tracked_large_trivial>()->value == 64);
    CHECK(copied.data() != moved.data());
    CHECK(tracking.statistics().allocation_count == 2);
  }
  moved.reset();
  CHECK(tracking.statistics().deallocation_count == 2);
  CHECK(tracking.statistics().bytes_in_use == 0);
}

// 原测试文件：value_any_noncopyable_fields_return_invalid_values_test.cpp

#include "meta_value_test_common.h"

using namespace caors::tests::meta_value;

TEST_CASE("meta any - noncopyable fields return invalid values", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  require_value_test_meta(test_registry_builder);

  REQUIRE(test_registry_builder.type<move_only_value>("caors.test.meta.move_only_value")
              .property<&move_only_value::value>("value")
              .commit() == caors::error{});

  move_only_value holder{std::make_unique<int>(7)};
  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::property field =
      require_reflected_field(test_registry, "caors.test.meta.move_only_value", "value");

  caors::any copied = field.get_any(caors::meta::make_any_ref(field.get_declaring_type(), holder));
  CHECK_FALSE(copied.valid());

  const move_only_value& readonly_holder = holder;
  auto referenced = field.get_ref(
      caors::meta::make_any_ref(field.get_declaring_type(), std::as_const(readonly_holder)));
  CHECK(referenced.valid());
  CHECK_FALSE(referenced.writable());
  const std::unique_ptr<int>* stored = referenced.try_cast<const std::unique_ptr<int>>();
  REQUIRE(stored != nullptr);
  REQUIRE(*stored);
  CHECK(**stored == 7);

  caors::any_ref writable =
      field.get_ref(caors::meta::make_any_ref(field.get_declaring_type(), holder));
  CHECK(writable.valid());
  CHECK(writable.writable());
  std::unique_ptr<int>* writable_stored = writable.try_cast<std::unique_ptr<int>>();
  REQUIRE(writable_stored != nullptr);
  *writable_stored = std::make_unique<int>(9);
  REQUIRE(holder.value);
  CHECK(*holder.value == 9);

  std::unique_ptr<int> replacement = std::make_unique<int>(13);
  CHECK_FALSE(writable.try_set(replacement));

  int numeric = 15;
  caors::any_ref numeric_ref = caors::meta::make_any_ref(numeric);
  CHECK(numeric_ref.try_set(21));
  CHECK(numeric == 21);
}

// 原测试文件：value_any_ref_creates_static_views_for_unregistered_nested_vectors_test.cpp

#include "meta_value_test_common.h"

using namespace caors::tests::meta_value;

TEST_CASE("meta any_ref - creates static type views for unregistered nested vectors", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  require_value_test_meta(test_registry_builder);

  std::vector<std::vector<int>> values{{1, 2}, {3}};

  caors::any_ref reference = caors::meta::make_any_ref(values);
  REQUIRE(reference.valid());
  CHECK(reference.get_type().name() == "std.vector<std.vector<i32>>");

  auto outer =
      reference.capability<caors::meta::cap::sequence, caors::meta::cap::access::read_write>()
          .value();
  REQUIRE(outer.valid());
  CHECK(outer.writable());
  const auto row_type = outer.get_type().capability<caors::meta::cap::sequence>().element_type();
  REQUIRE(row_type);
  CHECK(row_type.id());
  CHECK_FALSE(caors::meta::detail::type_access::registered_record_of(row_type));
  CHECK(row_type.name() == "std.vector<i32>");

  caors::any_ref first_row = outer.at(0).try_borrow();
  REQUIRE(first_row.valid());
  auto inner =
      first_row.capability<caors::meta::cap::sequence, caors::meta::cap::access::read_write>()
          .value();
  REQUIRE(inner.valid());
  CHECK(inner.get_type().capability<caors::meta::cap::sequence>().element_type().id() ==
        caors::meta::make_any<int>(0).get_type().id());

  caors::any_ref second = inner.at(1).try_borrow();
  REQUIRE(second.valid());
  CHECK(second.try_set(8));
  CHECK(values[0][1] == 8);

  CHECK(outer.insert(outer.size(),
                     caors::meta::make_any<std::vector<int>>(std::initializer_list<int>{13, 21})));
  REQUIRE(values.size() == 3);
  CHECK(values[2][0] == 13);
}

// 原测试文件：value_any_ref_static_fields_do_not_require_container_type_registration_test.cpp

#include "meta_value_test_common.h"

using namespace caors::tests::meta_value;

TEST_CASE("meta any - static type fields do not require container type registration", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  require_value_test_meta(test_registry_builder);

  caors::meta::registry_builder builder;
  REQUIRE(builder
              .type<unregistered_nested_vector_holder>(
                  "caors.test.meta.unregistered_nested_vector_holder")
              .property<&unregistered_nested_vector_holder::values>("values")
              .commit() == caors::error{});

  const auto registry = builder.build().value();
  auto reflected = registry.resolve("caors.test.meta.unregistered_nested_vector_holder");
  REQUIRE(reflected);
  auto values_field = reflected.find_property("values");
  REQUIRE(values_field);
  CHECK(values_field.get_type().name() == "std.vector<std.vector<i32>>");
  CHECK(values_field.size() == sizeof(std::vector<std::vector<int>>));
  CHECK(values_field.alignment() == alignof(std::vector<std::vector<int>>));
  CHECK(values_field.get_type().capability<caors::meta::cap::sequence>());
  CHECK(static_cast<bool>(
      values_field.get_type().capability<caors::meta::cap::sequence>().element_type().id()));
  CHECK_FALSE(
      registry
          .resolve(
              values_field.get_type().capability<caors::meta::cap::sequence>().element_type().id())
          .valid());
  CHECK(values_field.get_type());
  CHECK_FALSE(registry.resolve(values_field.get_type().id()));
  CHECK(values_field.get_type().capability<caors::meta::cap::sequence>().element_type());

  unregistered_nested_vector_holder holder{{{1, 2}, {3}}};
  auto outer = values_field.get_ref(caors::meta::make_any_ref(reflected, holder))
                   .capability<caors::meta::cap::sequence, caors::meta::cap::access::read_write>()
                   .value();
  REQUIRE(outer.valid());
  CHECK(outer.size() == 2);

  auto inner = outer.at(0)
                   .try_borrow()
                   .capability<caors::meta::cap::sequence, caors::meta::cap::access::read_write>()
                   .value();
  REQUIRE(inner.valid());
  CHECK(inner.get_type().capability<caors::meta::cap::sequence>().element_type().id() ==
        caors::meta::make_any<int>(0).get_type().id());
  CHECK(inner.at(0).try_borrow().try_set(5));
  CHECK(holder.values[0][0] == 5);
}

// 原测试文件：value_any_ref_references_external_typed_values_test.cpp

#include "meta_value_test_common.h"

using namespace caors::tests::meta_value;

TEST_CASE("meta any_ref - references external typed values", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  require_value_test_meta(test_registry_builder);

  int source = 7;
  caors::any_ref reference = caors::meta::make_any_ref(source);

  CHECK(reference.valid());
  CHECK(reference.writable());
  CHECK(reference.matches_type<int>());
  REQUIRE(reference.try_cast<const int>() != nullptr);
  CHECK(*reference.try_cast<const int>() == 7);

  int* writable = reference.try_cast<int>();
  REQUIRE(writable != nullptr);
  *writable = 11;
  CHECK(source == 11);
  CHECK(reference.try_set(13));
  CHECK(source == 13);

  caors::any copied = caors::meta::make_any<int>(17);
  CHECK(reference.try_set(copied));
  CHECK(source == 17);

  const int readonly = 3;
  auto readonly_reference = caors::meta::make_any_ref(std::as_const(readonly));
  CHECK(readonly_reference.valid());
  CHECK_FALSE(readonly_reference.writable());
  static_assert(std::same_as<decltype(readonly_reference.try_cast<int>()), const int*>);
  REQUIRE(readonly_reference.try_cast<const int>() != nullptr);
  CHECK(*readonly_reference.try_cast<const int>() == 3);

  int target = 0;
  caors::any_ref target_reference = caors::meta::make_any_ref(target);
  CHECK(target_reference.try_set(readonly_reference));
  CHECK(target == 3);
}

// 原测试文件：value_any_stores_copied_values_test.cpp

#include "meta_value_test_common.h"

using namespace caors::tests::meta_value;

TEST_CASE("meta any - stores copied values", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  require_value_test_meta(test_registry_builder);

  int source = 7;
  caors::any stored = caors::meta::make_any<int>(source);

  CHECK(stored.valid());
  CHECK(stored.get_type().id() == caors::meta::make_any<int>(0).get_type().id());
  CHECK(stored.get_type().name() == "i32");
  CHECK(stored.matches_type<int>());
  CHECK(stored.size() == sizeof(int));
  CHECK(stored.alignment() == alignof(int));

  source = 8;
  const int* read = stored.try_cast<const int>();
  REQUIRE(read != nullptr);
  CHECK(*read == 7);

  int* write = stored.try_cast<int>();
  REQUIRE(write != nullptr);
  *write = 9;
  CHECK(source == 8);
  CHECK(*stored.try_cast<const int>() == 9);

  CHECK(stored.try_set(10));
  CHECK(*stored.try_cast<const int>() == 10);
}

// 原测试文件：value_any_stores_small_trivial_values_inline_test.cpp

#include "meta_value_test_common.h"

using namespace caors::tests::meta_value;

TEST_CASE("meta any - stores small trivial values inline", "[meta]") {
  tracked_small_trivial::allocation_count = 0;
  tracked_small_trivial::deallocation_count = 0;

  tracked_small_trivial source{42};
  caors::any stored = caors::meta::make_any<tracked_small_trivial>(source);

  REQUIRE(stored.valid());
  REQUIRE(stored.try_cast<const tracked_small_trivial>() != nullptr);
  CHECK(stored.try_cast<const tracked_small_trivial>()->value == 42);
  CHECK(tracked_small_trivial::allocation_count == 0);

  caors::any copied = stored.clone();
  REQUIRE(copied.try_cast<const tracked_small_trivial>() != nullptr);
  CHECK(copied.try_cast<const tracked_small_trivial>()->value == 42);
  CHECK(tracked_small_trivial::allocation_count == 0);

  REQUIRE(stored.try_set(tracked_small_trivial{77}));
  CHECK(stored.try_cast<const tracked_small_trivial>()->value == 77);
  CHECK(copied.try_cast<const tracked_small_trivial>()->value == 42);

  caors::any moved = std::move(stored);
  CHECK_FALSE(stored.valid());
  REQUIRE(moved.try_cast<const tracked_small_trivial>() != nullptr);
  CHECK(moved.try_cast<const tracked_small_trivial>()->value == 77);

  moved.reset();
  copied.reset();
  CHECK(tracked_small_trivial::allocation_count == 0);
  CHECK(tracked_small_trivial::deallocation_count == 0);
}

namespace {
struct borrow_only_value {
  int value{};
  ~borrow_only_value() noexcept(false) {}
};
struct movable_small_value {
  int* destroyed;
  explicit movable_small_value(int& counter) : destroyed(&counter) {}
  movable_small_value(const movable_small_value&) = default;
  movable_small_value(movable_small_value&& source) noexcept
      : destroyed(std::exchange(source.destroyed, nullptr)) {}
  ~movable_small_value() {
    if (destroyed)
      ++*destroyed;
  }
};
}

TEST_CASE("抛析构类型可反射借用但无法创建拥有值", "[meta]") {
  using namespace caors::meta;
  borrow_only_value source{17};
  auto ref = caors::meta::make_any_ref(source);
  REQUIRE(ref);
  CHECK(ref.size() == sizeof(source));
  CHECK(ref.get_type().storage_ops() == nullptr);
  REQUIRE(ref.get_type().native_ops());
  CHECK(ref.try_cast<const borrow_only_value>()->value == 17);
  borrow_only_value replacement{29};
  CHECK(ref.try_set(replacement));
  CHECK(source.value == 29);
  CHECK_FALSE(ref.to_any());
  CHECK_FALSE(make_any(ref.get_type()));
}

TEST_CASE("Any 内联搬迁非平凡小值并结束源对象寿命", "[meta]") {
  caors::tracking_resource tracking;
  int destroyed = 0;
  movable_small_value source{destroyed};
  auto original = caors::meta::make_any<movable_small_value>(std::allocator_arg, &tracking, source);
  REQUIRE(original);
  const void* previous = original.data();
  auto moved = std::move(original);
  CHECK_FALSE(original);
  REQUIRE(moved.try_cast<const movable_small_value>());
  CHECK(moved.data() != previous);
  CHECK(moved.try_cast<const movable_small_value>()->destroyed == &destroyed);
  CHECK(tracking.statistics().allocation_count == 0);
  moved.reset();
  CHECK(destroyed == 1);
}
