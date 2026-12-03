// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta.h"
#include "caors/meta/cap/sequence.h"
#include "caors/meta/registry_builder.h"
#include "caors/registration.h"

#include "caors/meta/cap/intrinsic_traits.h"

#include <catch2/catch_all.hpp>

#include <cstdint>
#include <optional>
#include <string_view>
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
  static bool validate(const cap::capability_binding<creator_capability>& b) {
    return b.ops.valid();
  }
};
class creator_facade final : public cap::type_capability_base<creator_capability> {
  friend class caors::meta::type;
  using type_capability_base::type_capability_base;

public:
  [[nodiscard]] int value() const noexcept { return valid() ? binding_->ops.value() : 0; }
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
  static bool validate(const cap::capability_binding<matrix_capability>& b) {
    return b.ops.valid();
  }
};

class matrix_facade final : public cap::type_capability_base<matrix_capability> {
  friend class caors::meta::type;
  using type_capability_base::type_capability_base;
};

template <cap::access A>
class matrix_view final : public cap::type_capability_view_base<matrix_capability, A> {
  friend class cap::type_capability_base<matrix_capability>;
  using cap::type_capability_view_base<matrix_capability, A>::type_capability_view_base;

public:
  [[nodiscard]] std::size_t rows() const { return this->binding_->ops.rows(this->data()); }
  [[nodiscard]] std::size_t columns() const { return this->binding_->ops.columns(this->data()); }
  [[nodiscard]] int get(std::size_t row, std::size_t column) const {
    return this->binding_->ops.get(this->data(), row, column);
  }
  void set(std::size_t row, std::size_t column, int value) const
    requires(A == cap::access::read_write)
  {
    this->binding_->ops.set(this->host_.mutable_data(), row, column, value);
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
class configured_matrix_facade final
    : public cap::type_capability_base<configured_matrix_capability> {
  friend class caors::meta::type;
  using type_capability_base::type_capability_base;

public:
  [[nodiscard]] int bias() const { return binding_->data.bias; }
  [[nodiscard]] std::size_t rows(const configured_matrix& matrix) const {
    return binding_->ops.rows(&matrix);
  }
};

struct static_capability_data {
  int (*read)();
};

struct static_capability_type {};

struct named_capability {};

struct first_extension_capability {
  int (*read)();
};

struct second_extension_capability {
  int (*read)();
};

struct extension_capability_type {};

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
    caors::meta::capability_builder::add_convention<test_builder_rows, std::size_t() noexcept>::
        add_convention<test_builder_columns, std::size_t() noexcept>::add_convention<
            test_builder_get,
            int(std::size_t, std::size_t)>::add_convention<test_builder_set,
                                                           void(std::size_t, std::size_t, int)>::
            add_type_convention<test_builder_create, builder_proxy_matrix()>::add_type_convention<
                test_builder_make, builder_proxy_matrix()>::build;

} // namespace

namespace caors::meta {

template <> struct capability_traits<named_capability> {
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

} // namespace caors::meta

namespace caors::meta::capabilities {

struct first_extension_module {};
struct second_extension_module {};

template <> struct static_capability<static_capability_data, static_capability_type> {
  [[nodiscard]] static const static_capability_data* get() {
    static const static_capability_data data{[] { return 42; }};
    return &data;
  }
};

template <>
struct module_static_capability_list<custom_static_capability_module, static_capability_type> {
  using type = type_list<static_capability_data>;
};

template <> struct static_capability<first_extension_capability, extension_capability_type> {
  [[nodiscard]] static const first_extension_capability* get() {
    static const first_extension_capability data{[] { return 11; }};
    return &data;
  }
};

template <> struct static_capability<second_extension_capability, extension_capability_type> {
  [[nodiscard]] static const second_extension_capability* get() {
    static const second_extension_capability data{[] { return 22; }};
    return &data;
  }
};

template <>
struct module_static_capability_list<first_extension_module, extension_capability_type> {
  using type = type_list<first_extension_capability>;
};

template <>
struct module_static_capability_list<second_extension_module, extension_capability_type> {
  using type = type_list<second_extension_capability>;
};

template <> struct extension_static_capability_modules<extension_capability_type> {
  using type = type_list<first_extension_module, second_extension_module>;
};

} // namespace caors::meta::capabilities

TEST_CASE("meta - capability info exposes optional stable metadata", "[meta]") {
  const caors::meta::capability_info info = caors::meta::capability_info_of<named_capability>();

  CHECK(info.valid());
  CHECK(info.key == caors::meta::capability_key_of<named_capability>());
  CHECK(info.name == "caors.test.meta.named_capability");
  CHECK(info.stable_guid);
  CHECK(info.version == 3);
}

TEST_CASE("描述数据由注册表持有并按类型查询", "[meta]") {
  runtime_capability capability{7};

  CHECK(caors::meta::resolve<runtime_capability_type>().metadata().find<runtime_capability>() ==
        nullptr);
  REQUIRE(caors::registration::type_<runtime_capability_type>("caors.test.runtime_capability_type")
              .metadata(capability)
              .commit()
              .succeeded());

  const caors::meta::type type = caors::meta::resolve<runtime_capability_type>();
  const runtime_capability* found = type.metadata().find<runtime_capability>();
  REQUIRE(found != nullptr);
  capability.value = 0;
  CHECK(found != &capability);
  CHECK(found->value == 7);
}

TEST_CASE("枚举显式注册借用的能力时保留原地址", "[meta]") {
  static const creator_ops capability{&creator_value};
  REQUIRE(caors::registration::enum_<runtime_capability_enum>("caors.test.runtime_capability_enum")
              .capability<creator_ops>(&capability)
              .commit()
              .succeeded());
  CHECK(caors::meta::resolve<runtime_capability_enum>().get_raw_ops<creator_ops>() == &capability);
}

TEST_CASE("自定义矩阵协议拥有函数表并按宿主权限绑定视图", "[meta]") {
  matrix_ops local_capability{
      &matrix_rows,
      &matrix_columns,
      &matrix_get,
      &matrix_set,
  };

  REQUIRE(caors::registration::type_<owned_matrix>("caors.test.owned_matrix")
              .capability(cap::capability_binding<matrix_capability>{local_capability})
              .commit()
              .succeeded());

  const caors::meta::type type = caors::meta::resolve<owned_matrix>();
  local_capability = {};
  auto capability = type.capability<matrix_capability>();
  REQUIRE(capability);

  owned_matrix matrix{};
  auto matrix_ref = caors::meta::any_ref::from(matrix);
  auto view = capability.bind<cap::access::read_write>(matrix_ref);
  REQUIRE(view);
  view->set(1, 0, 17);
  CHECK(view->rows() == 2);
  CHECK(view->columns() == 2);
  CHECK(matrix.values[2] == 17);

  auto readonly = matrix_ref.as_const().capability<matrix_capability>();
  REQUIRE(readonly);
  CHECK(readonly->get(1, 0) == 17);
  CHECK_FALSE(
      capability.bind<cap::access::read_write>(caors::meta::any_ref::from(std::as_const(matrix))));

  int wrong_value = 0;
  CHECK_FALSE(capability.bind(caors::meta::any_ref::from(wrong_value)));
}

TEST_CASE("纯类型级创建器协议通过 facade 调用", "[meta]") {
  creator_ops local_ops{&creator_value};

  REQUIRE(caors::registration::type_<creator_capability_type>("caors.test.creator_capability_type")
              .capability(cap::capability_binding<creator_capability>{local_ops})
              .commit()
              .succeeded());

  const caors::meta::type type = caors::meta::resolve<creator_capability_type>();
  const auto capability = type.capability<creator_capability>();

  REQUIRE(capability);
  CHECK(capability.get_type().id() == type.id());
  CHECK(capability.value() == 31);
}

TEST_CASE("meta - type capability combines ops and dynamic data", "[meta]") {
  matrix_ops local_ops{
      &matrix_rows,
      &matrix_columns,
      &matrix_get,
      &matrix_set,
  };
  matrix_settings settings{13};

  REQUIRE(
      caors::registration::type_<configured_matrix>("caors.test.configured_matrix")
          .capability(cap::capability_binding<configured_matrix_capability>{local_ops, settings})
          .commit()
          .succeeded());

  const caors::meta::type type = caors::meta::resolve<configured_matrix>();
  settings.bias = 0;
  const auto view = type.capability<configured_matrix_capability>();
  REQUIRE(view);
  CHECK(view.get_type().id() == type.id());
  CHECK(view.bias() == 13);

  configured_matrix matrix{};
  CHECK(view.rows(matrix) == 2);
}

TEST_CASE("meta - proxy capability builder generates convention facade", "[meta]") {
  REQUIRE(caors::registration::type_<builder_proxy_matrix>("caors.test.builder_proxy_matrix")
              .capability<builder_matrix_capability>()
              .commit()
              .succeeded());

  const caors::meta::type type = caors::meta::resolve<builder_proxy_matrix>();
  builder_proxy_matrix matrix{};
  using C = builder_matrix_capability;
  namespace cap = caors::meta::cap;
  const auto facade = type.capability<C>();
  REQUIRE(facade);
  CHECK(facade.create().values[0] == 5);
  CHECK(facade.make().values[1] == 9);
  const auto host = caors::meta::any_ref::from(matrix);
  auto reader = host.capability<C>();
  REQUIRE(reader);
  reader->set(1, 1, 12);
  CHECK(reader->get(1, 1) == 0);
  CHECK(reader->columns() == 2);
  auto writer = host.capability<C, cap::access::read_write>();
  REQUIRE(writer);
  writer->set(1, 1, 21);
  CHECK(reader->get(1, 1) == 21);
  REQUIRE(type.get_raw_ops<C::ops_type>());
  CHECK_FALSE(caors::meta::detail::find_type_capability(
      type, caors::meta::capability_key_of<C::ops_type>()));
}

TEST_CASE("Proxy 绑定校验函数表、宿主权限和注册代", "[meta]") {
  using namespace caors;
  using C = builder_matrix_capability;
  constexpr auto id = guid::literal("114d3a0f-6a22-4fd3-8bc6-43bd644bbe7c");
  meta::registry_builder first, second;
  REQUIRE(
      first.type<builder_proxy_matrix>(id).capability(meta::cap::capability_binding<C>{}).commit());
  REQUIRE_FALSE(first.type<builder_proxy_matrix>(id)
                    .capability(C::model<builder_proxy_matrix>::make())
                    .commit());
  REQUIRE_FALSE(second.type<builder_proxy_matrix>(id)
                    .capability(C::model<builder_proxy_matrix>::make())
                    .commit());
  auto registry = first.build().value();
  auto other = second.build().value();
  auto owner = registry.resolve<builder_proxy_matrix>();
  auto facade = owner.capability<C>();
  REQUIRE(facade);
  builder_proxy_matrix matrix{};
  CHECK_FALSE(facade.bind(meta::any_ref::from(other.resolve<builder_proxy_matrix>(), &matrix)));
  const auto reader = facade.bind(meta::any_ref::from(owner, &matrix).as_const());
  REQUIRE(reader);
  CHECK(reader->rows() == 2);
  auto readonly = meta::any_ref::from(owner, &std::as_const(matrix));
  CHECK_FALSE(facade.bind<meta::cap::access::read_write>(readonly));
}

TEST_CASE("单独登记 Proxy 函数表只能通过 raw ops 查询", "[meta]") {
  using namespace caors;
  using C = builder_matrix_capability;
  meta::registry registry;
  meta::context ctx{registry};
  const auto* ops = C::model<builder_proxy_matrix>::get();
  REQUIRE(registration::type_<builder_proxy_matrix>(ctx, "legacy.matrix")
              .capability(ops)
              .commit()
              .succeeded());
  const auto owner = meta::resolve<builder_proxy_matrix>(ctx);
  CHECK(owner.get_raw_ops<C::ops_type>() == ops);
  CHECK_FALSE(owner.capability<C>());
}

TEST_CASE("meta - type capability facade binds built in value views", "[meta]") {
  std::vector<int> values{1, 2, 3};
  const caors::meta::type sequence_type = caors::meta::resolve<std::vector<int>>();

  const auto sequence = sequence_type.capability<caors::meta::cap::sequence>();
  REQUIRE(sequence);
  CHECK(sequence_type.capability<caors::meta::cap::sequence>());
  CHECK(sequence.element_type().id() == caors::meta::resolve<int>().id());

  const auto view = sequence.bind(caors::meta::any_ref::from(values));
  REQUIRE(view);
  CHECK(view->size() == 3);

  const auto direct_view =
      caors::meta::any_ref::from(values).capability<caors::meta::cap::sequence>();
  REQUIRE(direct_view);
  CHECK(direct_view->size() == 3);

  int wrong_value = 0;
  CHECK_FALSE(sequence.bind(caors::meta::any_ref::from(wrong_value)));
  CHECK_FALSE(caors::meta::resolve<int>().capability<caors::meta::cap::sequence>());
}

TEST_CASE("meta - enum type capability facade converts bound enum values", "[meta]") {
  facade_enum value = facade_enum::high;
  const caors::meta::type type = caors::meta::resolve<facade_enum>();

  namespace cap = caors::meta::cap;
  auto capability = type.capability<cap::enumeration>();
  REQUIRE(capability);
  CHECK(capability.is_signed());
  auto ref = caors::meta::any_ref::from(value);
  auto view = capability.bind<cap::access::read_write>(ref);
  REQUIRE(view);
  CHECK(view->read() == cap::enumeration_number{std::int64_t{9}});
  CHECK(view->write(std::int64_t{-1}));
  CHECK(value == facade_enum::low);
  auto direct = ref.capability<cap::enumeration>();
  REQUIRE(direct);
  CHECK(direct->read() == cap::enumeration_number{std::int64_t{-1}});
  const facade_enum readonly_value = facade_enum::high;
  auto readonly = caors::meta::any_ref::from(readonly_value);
  CHECK(capability.bind(readonly));
  CHECK_FALSE(capability.bind<cap::access::read_write>(readonly));
  int wrong_type = 0;
  CHECK_FALSE(capability.bind(caors::meta::any_ref::from(wrong_type)));
}

TEST_CASE("meta - capability static provider can be registered into type data", "[meta]") {
  const static_capability_data* capability =
      caors::meta::capabilities::get<static_capability_data, static_capability_type>();
  REQUIRE(capability != nullptr);
  CHECK(capability->read() == 42);

  REQUIRE(caors::registration::type_<static_capability_type>("caors.test.static_capability_type")
              .capability<static_capability_data>()
              .commit()
              .succeeded());

  const caors::meta::type type = caors::meta::resolve<static_capability_type>();
  const static_capability_data* found = type.get_raw_ops<static_capability_data>();
  REQUIRE(found != nullptr);
  CHECK(found == capability);
}

TEST_CASE("meta - type view resolves static capabilities", "[meta]") {
  const caors::meta::type type = caors::meta::resolve<static_capability_type>();
  const static_capability_data* found = type.get_raw_ops<static_capability_data>();
  REQUIRE(found != nullptr);
  CHECK(found->read() == 42);
  CHECK(type.has_raw_ops<static_capability_data>());
}

TEST_CASE("meta - static capability modules can be extended by module tag list", "[meta]") {
  const caors::meta::type type = caors::meta::resolve<extension_capability_type>();

  const first_extension_capability* first = type.get_raw_ops<first_extension_capability>();
  REQUIRE(first != nullptr);
  CHECK(first->read() == 11);

  const second_extension_capability* second = type.get_raw_ops<second_extension_capability>();
  REQUIRE(second != nullptr);
  CHECK(second->read() == 22);
}
