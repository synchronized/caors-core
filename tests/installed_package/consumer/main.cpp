// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/assert.h"
#include "caors/base/clock.h"
#include "caors/base/sha256.h"
#include "caors/containers/containers.h"
#include "caors/containers/small_vector.h"
#include "caors/core/storage_ops.h"
#include "caors/identity/compiler_type_name.h"
#include "caors/identity/guid.h"
#include "caors/identity/string_name.h"
#include "caors/identity/stable_type_id.h"
#include "caors/identity/type_id.h"
#include "caors/identity/type_declaration.h"
#include "caors/math/constants.h"
#include "caors/math/geometry/intersection.h"
#include "caors/math/quaternion.h"
#include "caors/math/transform.h"
#include "caors/math/vector.h"
#include "caors/memory/heap.h"
#include "caors/memory/memory_block.h"
#include "caors/memory/memory_tag.h"
#include "caors/memory/tracking.h"
#include "caors/meta.h"
#include "caors/meta/cap/argument_conversion.h"
#include "caors/meta/cap/info.h"
#include "caors/meta/cap/proxy.h"
#include "caors/meta/cap/sequence/model.h"
#include "caors/meta/cap/sequence/std.h"
#include "caors/meta/native_type_ops.h"
#include "caors/meta/registration.h"
#include "caors/meta/registry_builder.h"
#include "caors/platform/shared_library.h"
#include "caors/serialization.h"
#include "caors/serialization/json/field_reader.h"
#include "caors/serialization/json/writer.h"
#include "caors/serialization/messagepack/writer.h"
#include "caors/version.h"
#include "removed_io_api.h"
#include <glm/glm.hpp>

#if __has_include(<caors/meta/detail/overload_set_record.h>) || \
    __has_include(<caors/meta/detail/method/overload_set_record.h>) || \
    __has_include(<caors/meta/detail/method/overloads_record.h>)
#error "重载集记录只应在库内部可见"
#endif
#if __has_include(<caors/meta/property_accessor.h>)
#error "obsolete property_accessor.h"
#endif
#if __has_include(<caors/identity/type_name.h>)
#error "obsolete type_name.h"
#endif
#if __has_include(<caors/identity/type_guid.h>)
#error "安装包不应包含已移除的类型 GUID 转发头"
#endif

#if __has_include(<caors/registration.h>) || __has_include(<caors/registration/type_builder.h>) || \
    __has_include(<caors/registration/enum_builder.h>) || __has_include(<caors/registration/batch.h>)
#error "安装包仍包含旧顶级类型注册头"
#endif

#if __has_include(<caors/core/type_identity.h>) || __has_include(<caors/error.h>) || \
    __has_include(<caors/result.h>) || \
    __has_include(<caors/meta/value/any_storage.h>) || \
    __has_include(<caors/meta/value/any_value.h>) || \
    __has_include(<caors/meta/detail/type_identity.h>)
#error "安装包仍包含已退役的转发头"
#endif

#if __has_include(<caors/tasks.h>) || __has_include(<caors/tasks/task.h>) || \
    __has_include(<caors/tasks/executor.h>) || __has_include(<caors/tasks/execution_context.h>) || \
    __has_include(<caors/tasks/external_executor.h>) || __has_include(<caors/tasks/thread_pool.h>) || \
    __has_include(<caors/tasks/request.h>) || __has_include(<caors/tasks/coroutine.h>) || \
    __has_include(<caors/tasks/inline_executor.h>)
#error "安装包仍包含已退役的 Tasks 接口"
#endif

#if __has_include(<caors/meta/cap/type_capability_base.h>) || \
    __has_include(<caors/meta/cap/type_capability_view_base.h>) || \
    __has_include(<caors/meta/cap/detail/intrinsic_capabilities.h>)
#error "安装包仍包含改名前的能力基类或固有绑定头"
#endif

#if __has_include(                                                                                 \
    <caors/meta/identity_id.h>) || __has_include(<caors/meta/detail/canonical_type_name.h>)
#error "安装包仍包含迁移到 Base 的类型身份头"
#endif

#if __has_include(<caors/base/type_id_debug.h>) || \
    __has_include(<caors/base/detail/compiler_type_name.hpp>)
#error "安装包仍包含已退役的类型编号诊断头或旧类型名称头"
#endif

#if __has_include(<caors/core/containers.h>)
#error "安装包仍包含已迁移到 Base 的旧容器头"
#endif

#if __has_include(<caors/meta/property_constraints.h>)
#error "安装包仍包含已退役的 Meta 属性约束"
#endif

#if __has_include(<caors/meta/metadata.h>)
#error "安装包仍包含已退役的字符串键元数据接口"
#endif

#if __has_include(<caors/meta/cap/identity.h>)
#error "安装包仍包含已退役的独立能力编号头"
#endif

#if __has_include(<caors/meta/capability.h>) || __has_include(<caors/meta/capability_traits.h>) || \
    __has_include(<caors/meta/static_capability.h>) || __has_include(<caors/meta/proxy.h>) || \
    __has_include(<caors/meta/detail/capability_data.h>) || \
    __has_include(<caors/meta/detail/enumeration_registration.h>)
#error "安装包仍包含已迁移的能力或枚举登记头"
#endif

#if __has_include(<caors/meta/type_semantics.h>)
#error "安装包仍包含已退役的类型分类接口"
#endif

#if __has_include(<caors/meta/value_ops.h>)
#error "安装包仍提供已拆分的原生值操作表"
#endif

#if __has_include(<caors/meta/value/variant.h>)
#error "安装包不应提供旧可变 DOM 编辑接口"
#endif

#if __has_include(<caors/memory/pmr.h>)
#error "标准 PMR 直接接入，不再安装双向适配头"
#endif

#if __has_include(<caors/core/locator.h>)
#error "Foundation 安装包不再提供进程级服务定位器"
#endif

#if __has_include(<caors/plugins.h>) || __has_include(<caors/plugins/abi.h>) ||                    \
    __has_include(<caors/plugins/plugin_host.h>) || __has_include(<caors/plugins/plugin_binary.h>) || \
    __has_include(<caors/plugins/meta_registration.h>)
#error "宿主的插件协议不应随 Foundation 安装"
#endif

#if __has_include(<caors/plugins/plugin_manager.h>)
#error "宿主负责的插件管理器不应随 CAORS 安装"
#endif

#if __has_include(<caors/plugins/manifest.h>) || __has_include(<caors/plugins/semantic_version.h>)
#error "宿主负责的插件清单和版本范围头不应随 CAORS 安装"
#endif

#if __has_include(<caors/plugins/registration_scope.h>)
#error "插件资源清理作用域已迁出 CAORS"
#endif

#if __has_include(<caors/plugins/plugin_library_lease.h>)
#error "宿主共享动态库所有权后不应再安装专用租约头"
#endif

#if __has_include(<caors/object/registry.h>) || __has_include(<caors/object/factory.h>) || \
    __has_include(<caors/object/registration.h>) || __has_include(<caors/object/object_factory_capability.h>)
#error "旧对象注册与工厂头不应随 CAORS 安装"
#endif

#include <array>
#include <iostream>
#include <memory>
#include <memory_resource>
#include <optional>
#include <type_traits>
#include <utility>
#include <vector>

namespace {

namespace cap = caors::meta::cap;
static_assert(cap::contract<cap::sequence>);
using vector_model = cap::model<cap::sequence, cap::sequence_traits<std::vector<int>>>;
static_assert(std::is_same_v<decltype(vector_model::make()), cap::binding<cap::sequence>>);
static_assert(std::is_same_v<decltype(cap::contract_info_of<cap::sequence>()), cap::contract_info>);

static_assert(
    std::is_same_v<decltype(caors::meta::type{}.storage_ops()), const caors::storage_ops*>);
static_assert(std::is_same_v<decltype(caors::meta::type{}.native_ops()),
                             const caors::meta::native_type_ops*>);

template <typename R>
concept replaceable_default_resource =
    requires(R* resource) { set_default_memory_resource(resource); };
static_assert(!replaceable_default_resource<caors::callback_memory_resource>);
static_assert(std::is_same_v<caors::vector<int, std::allocator<int>>, std::vector<int>>);
static_assert(caors::declared_type_name<caors::string>() == "caors.string");
static_assert(caors::declared_stable_type_id<const std::int32_t&>() ==
              caors::stable_type_id::literal("705f4179-7f85-481c-96f4-af6cdc5bc9db"));
static_assert(std::is_same_v<caors::memory_resource, std::pmr::memory_resource>);

struct consumer_record {
  int id = 0;
  int count = 0;
};

template <typename... Args>
concept writes_messagepack =
    requires(Args&... args) { caors::serialization::messagepack::encode(args...); };
template <typename... Args>
concept reads_messagepack =
    requires(Args&... args) { caors::serialization::messagepack::restore_into(args...); };
template <class... Args>
concept writes_json = requires(Args&... args) { caors::serialization::json::encode(args...); };
template <class... Args>
concept reads_json = requires(Args&... args) { caors::serialization::json::restore_into(args...); };
namespace text_api {
using namespace caors::serialization;
template <class... Args>
concept makes_text = requires(Args&... args) { to_text(args...); };
template <class... Args>
concept fills_text = requires(Args&... args) { write_text_to(args...); };
static_assert(!makes_text<consumer_record> && !makes_text<execution_options, consumer_record>);
static_assert(!fills_text<consumer_record, caors::string> &&
              !fills_text<execution_options, consumer_record, caors::string>);
} // namespace text_api
namespace value_api {
using namespace caors::serialization;
template <class... Args>
concept captures = requires(Args&... args) { to_value(args...); };
template <class... Args>
concept restores = requires(Args&... args) { read_value_from(args...); };
static_assert(!captures<execution_options, consumer_record>);
static_assert(!captures<consumer_record> && !captures<caors::any> && !captures<caors::any_ref>);
static_assert(!restores<consumer_record, caors::value> &&
              !restores<execution_options, consumer_record, caors::value>);
template <class... Args>
concept writes_fields = requires(Args&... args) { serialize(args...); };
template <class... Args>
concept reads_fields = requires(Args&... args) { deserialize(args...); };
static_assert(!writes_fields<consumer_record, field_writer> &&
              !writes_fields<execution_options, consumer_record, field_writer>);
static_assert(!reads_fields<consumer_record, field_reader> &&
              !reads_fields<execution_options, consumer_record, field_reader>);
} // namespace value_api
using caors::serialization::execution_options;
static_assert(std::derived_from<caors::serialization::json::field_reader,
                                caors::serialization::field_reader>);
static_assert(std::derived_from<caors::serialization::json::writer, caors::serialization::writer>);
static_assert(
    std::derived_from<caors::serialization::messagepack::writer, caors::serialization::writer>);
static_assert(writes_json<caors::serialization::plan, consumer_record>);
static_assert(reads_json<caors::serialization::plan, consumer_record, std::string_view>);
static_assert(!writes_json<consumer_record>);
static_assert(!writes_json<consumer_record, caors::serialization::json::options>);
static_assert(!writes_json<execution_options, consumer_record>);
static_assert(
    !writes_json<execution_options, consumer_record, caors::serialization::json::options>);
static_assert(!reads_json<consumer_record, std::string_view>);
static_assert(!reads_json<consumer_record, std::string_view, caors::serialization::json::options>);
static_assert(!reads_json<execution_options, consumer_record, std::string_view>);
static_assert(!reads_json<execution_options, consumer_record, std::string_view,
                          caors::serialization::json::options>);
static_assert(!writes_messagepack<consumer_record>);
static_assert(!writes_messagepack<caors::serialization::execution_options, consumer_record>);
static_assert(!reads_messagepack<consumer_record, std::span<const std::byte>>);
static_assert(!reads_messagepack<caors::serialization::execution_options, consumer_record,
                                 std::span<const std::byte>>);

[[nodiscard]] bool check(caors::error status, const char* step) {
  if (status.ok()) {
    return true;
  }

  std::cerr << step << " 失败，错误码：" << static_cast<int>(status.value()) << '\n';
  return false;
}

} // namespace

static_assert(std::is_same_v<caors::vec3, glm::vec3>);
static_assert(std::is_same_v<caors::quat, glm::quat>);

int main() {
  const caors::math::triangle face{{0, 0, -2}, {1, 0, -2}, {0, 1, -2}};
  const caors::math::ray ray{{0.25F, 0.25F, 0}, caors::math::direction::forward};
  const auto hit = caors::math::intersect(ray, face);
  if (!hit || hit->t != 2)
    return 1;
  glm::mat4 local{1};
  local[3] = glm::vec4{3, 4, 5, 1};
  if (caors::math::transform_point(local, caors::vec3{1, 2, 3}) != caors::vec3{4, 6, 8})
    return 1;
  std::array<std::byte, 512> storage;
  std::pmr::monotonic_buffer_resource arena{storage.data(), storage.size()};
  caors::tracking_resource allocations{&arena};
  {
    std::pmr::vector<int> values{&allocations};
    values.push_back(42);
    auto block = caors::allocate_block(32, 32, &arena);
    if (block.resource() != &arena || values.back() != 42) {
      return 1;
    }
  }
  if (allocations.statistics().bytes_in_use != 0) {
    return 1;
  }
  static_assert(caors::steady_clock::is_steady);
  caors::sha256_hasher content;
  constexpr std::array payload{std::byte{'a'}, std::byte{'b'}, std::byte{'c'}};
  const auto digest = caors::sha256(payload);
  if (!digest || content.update(payload).failed() || content.digest() != *digest) {
    return 1;
  }
  constexpr auto dns = caors::guid::literal("6ba7b810-9dad-11d1-80b4-00c04fd430c8");
  const auto generated = caors::guid::v5(dns, "www.example.com");
  std::array<char, caors::guid::text_size> buffer;
  if (!CAORS_VERIFY(caors::guid::v4()) ||
      generated.format_to(buffer) != "2ed6657d-e927-568b-95e1-2665a8aea6a2") {
    return 1;
  }
  const caors::error duplicate = caors::meta::registration_errc::duplicate_name;
  if (duplicate.code() != caors::meta::registration_errc::duplicate_name ||
      duplicate == caors::serialization::errc::duplicate_name) {
    return 1;
  }
  const auto library = caors::shared_library::open({});
  if (library || std::error_code{library.error()} != caors::library_errc::invalid_path) {
    return 1;
  }
  const auto name = caors::string_name::intern("caors.test.installed.name");
  caors::unordered_set<caors::string_name, caors::string_name::hash, std::equal_to<>> names{name};
  if (!names.contains(name.view()) || caors::string_name::find(name.view()) != name) {
    return 1;
  }
  const auto native = caors::type_id_of<const int&>();
  static_assert(caors::compiler_type_name<int>() != caors::compiler_type_name<const int&>());
  if (!native || native != caors::meta::resolve<int>().id()) {
    return 1;
  }
  const auto tag = caors::register_memory_tag("caors.test.installed.pmr");
  const auto initial = caors::statistics(tag);
  auto* owned = caors::heap_create<consumer_record>(tag, 42, 7);
  caors::heap_destroy(owned);
  {
    caors::small_vector<caors::string, 1> words(caors::resource(tag));
    words.emplace_back("inline");
    words.emplace_back(256, 's');
    if (words.uses_inline_storage() ||
        words.back().get_allocator().resource() != words.resource()) {
      return 1;
    }
    using alloc = caors::allocator<int>;
    caors::vector<int> values{{1, 2}, alloc{caors::resource(tag)}};
    if (*values.get_allocator().resource() != caors::default_resource() || values.back() != 2) {
      return 1;
    }
  }
  if (caors::statistics(tag).live_bytes != initial.live_bytes) {
    return 1;
  }
  const caors::version linked_version = caors::get_version();
  if (linked_version != caors::k_version ||
      caors::get_version_string() != caors::k_version_string) {
    std::cerr << "安装头文件与链接库版本不一致\n";
    return 1;
  }

  caors::meta::registry_builder direct_registry;
  if (direct_registry.type<consumer_record>("consumer.record")
          .property<&consumer_record::id>("id")
          .commit()
          .failed())
    return 1;
  const auto direct_owner = direct_registry.build();
  if (!direct_owner || !direct_owner->resolve<consumer_record>().find_property("id"))
    return 1;

  namespace ser = caors::serialization;
  caors::meta::registry_builder types;
  if (!check(types
                 .type<consumer_record>(
                     caors::stable_type_id::literal("789c5e26-9be0-4f5f-90d2-7da47cc07edb"))
                 .property<&consumer_record::id>("id")(ser::field{.required = true})
                 .property<&consumer_record::count>("count")(ser::field{.required = true})
                 .metadata(ser::record{})
                 .commit(),
             "注册 consumer_record"))
    return 1;
  const auto registry = types.build();
  if (!registry)
    return 1;
  const auto reflected = registry->resolve<consumer_record>();
  consumer_record source{42, 7};
  const caors::meta::property id_property = reflected.find_property("id");
  const std::optional<int> reflected_id =
      id_property.try_get<int>(caors::meta::make_any_ref(reflected, source));
  if (!reflected.valid() || !id_property || reflected_id != source.id) {
    std::cerr << "安装包 meta 属性查询失败\n";
    return 1;
  }

  ser::plan_set_builder plans{*registry};
  if (!check(plans.add_root(reflected,
                            ser::plan_operation::capture | ser::plan_operation::restore_into),
             "登记序列化根"))
    return 1;
  const auto frozen = plans.build();
  if (!frozen)
    return 1;
  const auto plan = frozen->find(reflected);
  if (!plan)
    return 1;

  const auto snapshot = plan->capture(caors::meta::make_any_ref(reflected, std::as_const(source)));
  consumer_record restored{};
  if (!snapshot || !plan->restore_into(caors::meta::make_any_ref(reflected, restored), *snapshot) ||
      restored.id != source.id || restored.count != source.count) {
    std::cerr << "安装包只读采集或原地恢复失败\n";
    return 1;
  }

  const auto json = ser::json::encode(*plan, source);
  if (!json) {
    std::cerr << "安装包 JSON 写出失败，错误码：" << json.error().cause.value() << '\n';
    return 1;
  }

  consumer_record decoded{};
  const auto read = ser::json::restore_into(*plan, decoded, *json);
  if (!read || decoded.id != source.id || decoded.count != source.count) {
    std::cerr << "安装包 JSON 往返失败\n";
    return 1;
  }

  // 旧写出顺序为 id、count，固定输入独立验证同一份计划按名读取。
  const auto old = ser::json::restore_into(*plan, decoded, R"({"id":12,"count":3})");
  if (!old || decoded.id != 12 || decoded.count != 3) {
    std::cerr << "安装包读取旧字段顺序失败\n";
    return 1;
  }

  auto bytes = caors::serialization::messagepack::encode(*plan, source);
  if (!bytes || !caors::serialization::messagepack::restore_into(*plan, decoded, bytes->view()) ||
      decoded.id != source.id || decoded.count != source.count) {
    std::cerr << "安装包 MessagePack 往返失败" << std::endl;
    return 1;
  }

  auto input = ser::messagepack::open_reader(*plan, bytes->view());
  if (!input || !(*input)->root().find("count") || !(*input)->root().find("id")) {
    std::cerr << "安装包格式节点读取失败" << std::endl;
    return 1;
  }

  std::cout << "CAORS " << caors::get_version_string() << " installed consumer passed\n";
  return 0;
}
