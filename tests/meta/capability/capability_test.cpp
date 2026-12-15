// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta.h"
#include "caors/meta/cap/sequence.h"
#include "caors/meta/registration.h"
#include "caors/meta/registry_builder.h"

#include "caors/meta/cap/intrinsic_traits.h"

#include <catch2/catch_all.hpp>

#include <cstdint>
#include <optional>
#include <string_view>
#include <type_traits>
#include <vector>

namespace {
namespace cap = caors::meta::cap;

struct runtime_capability {
  int value = 0;
};

struct runtime_capability_type {};
enum class runtime_capability_enum { item };

struct creator_capability_type {};

struct creator_ops {
  int (*value)() = nullptr;

  [[nodiscard]] bool valid() const noexcept { return value != nullptr; }
};

class creator_facade;
struct creator_capability {
  using ops_type = creator_ops;
  using facade_type = creator_facade;
  static bool validate(const cap::binding<creator_capability>& b) { return b.ops.valid(); }
};
class creator_facade final : public cap::facade_base<creator_capability> {
  friend class caors::meta::type;
  using facade_base::facade_base;

public:
  [[nodiscard]] int value() const noexcept { return valid() ? binding_->ops.value() : 0; }
};

class alternate_creator_facade;
struct alternate_creator {
  using ops_type = creator_ops;
  using facade_type = alternate_creator_facade;
};
class alternate_creator_facade final : public cap::facade_base<alternate_creator> {
  friend class caors::meta::type;
  using facade_base::facade_base;

public:
  int value() const { return binding_->ops.value(); }
};

struct owned_matrix {
  int values[4]{};
};

struct configured_matrix {
  int values[4]{};
};

struct builder_proxy_matrix {
  int values[4]{};

  [[nodiscard]] static builder_proxy_matrix create() {
    builder_proxy_matrix matrix{};
    matrix.values[0] = 5;
    return matrix;
  }

  [[nodiscard]] std::size_t rows() const noexcept { return 2; }
  [[nodiscard]] std::size_t columns() const noexcept { return 2; }
  [[nodiscard]] int get(std::size_t row, std::size_t column) const {
    return values[row * 2 + column];
  }
  void set(std::size_t row, std::size_t column, int value) { values[row * 2 + column] = value; }
};

enum class facade_enum : int {
  low = -1,
  high = 9,
};

struct matrix_ops {
  std::size_t (*rows)(const void*) = nullptr;
  std::size_t (*columns)(const void*) = nullptr;
  int (*get)(const void*, std::size_t, std::size_t) = nullptr;
  void (*set)(void*, std::size_t, std::size_t, int) = nullptr;

  [[nodiscard]] bool valid() const noexcept {
    return rows != nullptr && columns != nullptr && get != nullptr && set != nullptr;
  }
};

template <cap::access A> class matrix_view;
class matrix_facade;
struct matrix_capability {
  using ops_type = matrix_ops;
  using facade_type = matrix_facade;
  template <cap::access A> using view_type = matrix_view<A>;
  static bool validate(const cap::binding<matrix_capability>& b) { return b.ops.valid(); }
};

class matrix_facade final : public cap::facade_base<matrix_capability> {
  friend class caors::meta::type;
  using facade_base::facade_base;
};

template <cap::access A> class matrix_view final : public cap::view_base<matrix_capability, A> {
  friend class cap::facade_base<matrix_capability>;
  using cap::view_base<matrix_capability, A>::view_base;

public:
  [[nodiscard]] std::size_t rows() const { return this->binding_->ops.rows(this->data()); }
  [[nodiscard]] std::size_t columns() const { return this->binding_->ops.columns(this->data()); }
  [[nodiscard]] int get(std::size_t row, std::size_t column) const {
    return this->binding_->ops.get(this->data(), row, column);
  }
  void set(std::size_t row, std::size_t column, int value) const
    requires(A == cap::access::read_write)
  {
    this->binding_->ops.set(this->host_.data(), row, column, value);
  }
};

struct matrix_settings {
  int bias = 0;
};

class configured_matrix_facade;
struct configured_matrix_capability {
  using ops_type = matrix_ops;
  using data_type = matrix_settings;
  using facade_type = configured_matrix_facade;
};
class configured_matrix_facade final : public cap::facade_base<configured_matrix_capability> {
  friend class caors::meta::type;
  using facade_base::facade_base;

public:
  [[nodiscard]] int bias() const { return binding_->data.bias; }
  [[nodiscard]] std::size_t rows(const configured_matrix& matrix) const {
    return binding_->ops.rows(&matrix);
  }
};

struct named_capability {};

[[nodiscard]] std::size_t matrix_rows(const void*) { return 2; }

[[nodiscard]] std::size_t matrix_columns(const void*) { return 2; }

[[nodiscard]] int matrix_get(const void* object, std::size_t row, std::size_t column) {
  const auto* matrix = static_cast<const owned_matrix*>(object);
  return matrix->values[row * 2 + column];
}

void matrix_set(void* object, std::size_t row, std::size_t column, int value) {
  auto* matrix = static_cast<owned_matrix*>(object);
  matrix->values[row * 2 + column] = value;
}

[[nodiscard]] int creator_value() noexcept { return 31; }

[[nodiscard]] builder_proxy_matrix make_builder_proxy_matrix() {
  builder_proxy_matrix matrix{};
  matrix.values[1] = 9;
  return matrix;
}

CAORS_META_DEF_MEM_DISPATCH(test_builder_rows, rows);
CAORS_META_DEF_MEM_DISPATCH(test_builder_columns, columns);
CAORS_META_DEF_MEM_DISPATCH(test_builder_get, get);
CAORS_META_DEF_MEM_DISPATCH(test_builder_set, set);
CAORS_META_DEF_TYPE_DISPATCH(test_builder_create, create);
CAORS_META_DEF_FREE_TYPE_DISPATCH(test_builder_make, make, &make_builder_proxy_matrix);

using builder_matrix_capability =
    caors::meta::cap::proxy::builder::add_convention<test_builder_rows, std::size_t() noexcept>::
        add_convention<test_builder_columns, std::size_t() noexcept>::add_convention<
            test_builder_get,
            int(std::size_t, std::size_t)>::add_convention<test_builder_set,
                                                           void(std::size_t, std::size_t, int)>::
            add_type_convention<test_builder_create, builder_proxy_matrix()>::add_type_convention<
                test_builder_make, builder_proxy_matrix()>::build;

using matrix_factory_dispatch = cap::proxy::free_function_dispatch<&make_builder_proxy_matrix>;
using matrix_factory_convention =
    cap::proxy::indexed_type_convention<0, matrix_factory_dispatch, builder_proxy_matrix()>;
static_assert(matrix_factory_dispatch::member<builder_proxy_matrix> == &make_builder_proxy_matrix);
static_assert(std::is_same_v<matrix_factory_convention::dispatch_type, matrix_factory_dispatch>);
static_assert(std::is_same_v<cap::proxy::convention_ops<matrix_factory_convention>::slot_type<0>,
                             cap::proxy::type_convention_slot<builder_proxy_matrix()>>);

} // namespace

namespace caors::meta::cap {

template <> struct contract_traits<named_capability> {
  static constexpr std::string_view name = "caors.test.meta.named_capability";
  static constexpr guid stable_guid = guid::from_bytes(guid::byte_array{
      0x2b,
      0x69,
      0x43,
      0x4a,
      0x4f,
      0x5c,
      0x42,
      0x17,
      0x88,
      0x2c,
      0x5f,
      0xe4,
      0x30,
      0x7a,
      0x9a,
      0x31,
  });
  static constexpr std::uint32_t version = 3;
};

} // namespace caors::meta::cap

TEST_CASE("meta - capability info exposes optional stable metadata", "[meta]") {
  const caors::meta::cap::contract_info info =
      caors::meta::cap::contract_info_of<named_capability>();

  CHECK(info.valid());
  CHECK(info.key == caors::meta::cap::contract_id<named_capability>());
  CHECK(info.name == "caors.test.meta.named_capability");
  CHECK(info.stable_guid);
  CHECK(info.version == 3);
}

TEST_CASE("描述数据由注册表持有并按类型查询", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  runtime_capability capability{7};

  CHECK(caors::meta::resolve<runtime_capability_type>().metadata().find<runtime_capability>() ==
        nullptr);
  REQUIRE(test_registry_builder.type<runtime_capability_type>("caors.test.runtime_capability_type")
              .metadata(capability)
              .commit()
              .ok());

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type type = test_registry.find_type<runtime_capability_type>();
  const runtime_capability* found = type.metadata().find<runtime_capability>();
  REQUIRE(found != nullptr);
  capability.value = 0;
  CHECK(found != &capability);
  CHECK(found->value == 7);
}

TEST_CASE("枚举以完整绑定登记显式协议", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  static const creator_ops capability{&creator_value};
  REQUIRE(test_registry_builder.type<runtime_capability_enum>("caors.test.runtime_capability_enum")
              .capability<creator_capability>({capability})
              .commit()
              .ok());
  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  CHECK(
      test_registry.find_type<runtime_capability_enum>().capability<creator_capability>().value() ==
      31);
}

TEST_CASE("自定义矩阵协议拥有函数表并按宿主权限绑定视图", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  matrix_ops local_capability{
      &matrix_rows,
      &matrix_columns,
      &matrix_get,
      &matrix_set,
  };

  REQUIRE(test_registry_builder.type<owned_matrix>("caors.test.owned_matrix")
              .capability(cap::binding<matrix_capability>{local_capability})
              .commit()
              .ok());

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type type = test_registry.find_type<owned_matrix>();
  local_capability = {};
  auto capability = type.capability<matrix_capability>();
  REQUIRE(capability);

  owned_matrix matrix{};
  auto matrix_ref = caors::meta::make_any_ref(type, matrix);
  auto view = capability.bind<cap::access::read_write>(matrix_ref);
  REQUIRE(view);
  view->set(1, 0, 17);
  CHECK(view->rows() == 2);
  CHECK(view->columns() == 2);
  CHECK(matrix.values[2] == 17);

  auto readonly = matrix_ref.as_const().capability<matrix_capability>();
  REQUIRE(readonly);
  CHECK(readonly->get(1, 0) == 17);
  static_assert(
      !std::convertible_to<decltype(caors::meta::make_any_ref(type, std::as_const(matrix))),
                           caors::any_ref>);

  int wrong_value = 0;
  CHECK_FALSE(capability.bind(caors::meta::make_any_ref(wrong_value)));
}

TEST_CASE("纯类型级创建器协议通过 facade 调用", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  creator_ops local_ops{&creator_value};

  REQUIRE(test_registry_builder.type<creator_capability_type>("caors.test.creator_capability_type")
              .capability(cap::binding<creator_capability>{local_ops})
              .commit()
              .ok());

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type type = test_registry.find_type<creator_capability_type>();
  const auto capability = type.capability<creator_capability>();

  REQUIRE(capability);
  CHECK(capability.get_type().id() == type.id());
  CHECK(capability.value() == 31);
}

TEST_CASE("meta - type capability combines ops and dynamic data", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  matrix_ops local_ops{
      &matrix_rows,
      &matrix_columns,
      &matrix_get,
      &matrix_set,
  };
  matrix_settings settings{13};

  REQUIRE(test_registry_builder.type<configured_matrix>("caors.test.configured_matrix")
              .capability(cap::binding<configured_matrix_capability>{local_ops, settings})
              .commit()
              .ok());

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type type = test_registry.find_type<configured_matrix>();
  settings.bias = 0;
  const auto view = type.capability<configured_matrix_capability>();
  REQUIRE(view);
  CHECK(view.get_type().id() == type.id());
  CHECK(view.bias() == 13);

  configured_matrix matrix{};
  CHECK(view.rows(matrix) == 2);
}

TEST_CASE("meta - proxy capability builder generates convention facade", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  REQUIRE(test_registry_builder.type<builder_proxy_matrix>("caors.test.builder_proxy_matrix")
              .capability(builder_matrix_capability::model<builder_proxy_matrix>::make())
              .commit()
              .ok());

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type type = test_registry.find_type<builder_proxy_matrix>();
  builder_proxy_matrix matrix{};
  using C = builder_matrix_capability;
  namespace cap = caors::meta::cap;
  const auto facade = type.capability<C>();
  REQUIRE(facade);
  CHECK(facade.create().values[0] == 5);
  CHECK(facade.make().values[1] == 9);
  const auto host = caors::meta::make_any_ref(type, matrix);
  auto reader = host.capability<C>();
  REQUIRE(reader);
  reader->set(1, 1, 12);
  CHECK(reader->get(1, 1) == 0);
  CHECK(reader->columns() == 2);
  auto writer = host.capability<C, cap::access::read_write>();
  REQUIRE(writer);
  writer->set(1, 1, 21);
  CHECK(reader->get(1, 1) == 21);
}

TEST_CASE("Proxy 绑定校验函数表、宿主权限和注册代", "[meta]") {
  using namespace caors;
  using C = builder_matrix_capability;
  constexpr auto id = guid::literal("114d3a0f-6a22-4fd3-8bc6-43bd644bbe7c");
  meta::registry_builder first, second;
  REQUIRE(first.type<builder_proxy_matrix>(caors::stable_type_id{id})
              .capability(meta::cap::binding<C>{})
              .commit()
              .failed());
  REQUIRE(first.type<builder_proxy_matrix>(caors::stable_type_id{id})
              .capability(C::model<builder_proxy_matrix>::make())
              .commit()
              .ok());
  REQUIRE(second.type<builder_proxy_matrix>(caors::stable_type_id{id})
              .capability(C::model<builder_proxy_matrix>::make())
              .commit()
              .ok());
  auto registry = first.build().value();
  auto other = second.build().value();
  auto owner = registry.resolve<builder_proxy_matrix>();
  auto facade = owner.capability<C>();
  REQUIRE(facade);
  builder_proxy_matrix matrix{};
  CHECK_FALSE(
      facade.bind(caors::meta::make_any_ref(other.resolve<builder_proxy_matrix>(), matrix)));
  const auto reader = facade.bind(caors::meta::make_any_ref(owner, matrix).as_const());
  REQUIRE(reader);
  CHECK(reader->rows() == 2);
  auto readonly = caors::meta::make_any_ref(owner, std::as_const(matrix));
  static_assert(!std::convertible_to<decltype(readonly), caors::any_ref>);
}

TEST_CASE("meta - type capability facade binds built in value views", "[meta]") {
  std::vector<int> values{1, 2, 3};
  const caors::meta::type sequence_type = caors::meta::resolve<std::vector<int>>();

  const auto sequence = sequence_type.capability<caors::meta::cap::sequence>();
  REQUIRE(sequence);
  CHECK(sequence_type.capability<caors::meta::cap::sequence>());
  CHECK(sequence.element_type().id() == caors::meta::resolve<int>().id());

  const auto view = sequence.bind(caors::meta::make_any_ref(values));
  REQUIRE(view);
  CHECK(view->size() == 3);

  const auto direct_view =
      caors::meta::make_any_ref(values).capability<caors::meta::cap::sequence>();
  REQUIRE(direct_view);
  CHECK(direct_view->size() == 3);

  int wrong_value = 0;
  CHECK_FALSE(sequence.bind(caors::meta::make_any_ref(wrong_value)));
  CHECK_FALSE(caors::meta::resolve<int>().capability<caors::meta::cap::sequence>());
}

TEST_CASE("meta - enum type capability facade converts bound enum values", "[meta]") {
  facade_enum value = facade_enum::high;
  const caors::meta::type type = caors::meta::resolve<facade_enum>();

  namespace cap = caors::meta::cap;
  auto capability = type.capability<cap::enumeration>();
  REQUIRE(capability);
  CHECK(capability.is_signed());
  auto ref = caors::meta::make_any_ref(value);
  auto view = capability.bind<cap::access::read_write>(ref);
  REQUIRE(view);
  CHECK(view->read() == cap::enumeration_number{std::int64_t{9}});
  CHECK(view->write(std::int64_t{-1}));
  CHECK(value == facade_enum::low);
  auto direct = ref.capability<cap::enumeration>();
  REQUIRE(direct);
  CHECK(direct->read() == cap::enumeration_number{std::int64_t{-1}});
  const facade_enum readonly_value = facade_enum::high;
  auto readonly = caors::meta::make_any_ref(readonly_value);
  CHECK(capability.bind(readonly));
  static_assert(!std::convertible_to<decltype(readonly), caors::any_ref>);
  int wrong_type = 0;
  CHECK_FALSE(capability.bind(caors::meta::make_any_ref(wrong_type)));
}

TEST_CASE("同一函数表类型的两个外部协议按 Contract 独立登记", "[meta]") {
  caors::meta::registry_builder builder;
  REQUIRE(builder.type<owned_matrix>()
              .capability<creator_capability>({{&creator_value}})
              .capability<alternate_creator>({{[] { return 12; }}})
              .commit()
              .ok());
  const auto registry = builder.build().value();
  auto owner = registry.resolve<owned_matrix>();
  REQUIRE(owner.capability<creator_capability>());
  CHECK(owner.capability<creator_capability>().value() == 31);
  REQUIRE(owner.capability<alternate_creator>());
  CHECK(owner.capability<alternate_creator>().value() == 12);
  CHECK_FALSE(caors::meta::resolve<owned_matrix>().capability<alternate_creator>());
}
