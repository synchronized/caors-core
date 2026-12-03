// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/error.h"
#include "caors/platform/shared_library.h"
#include "caors/serialization/plan_set.h"

#include "caors/memory/tracking.h"
#include "caors/meta/cap/associative.h"
#include "caors/meta/cap/enumeration.h"
#include "caors/meta/cap/optional.h"
#include "caors/meta/cap/sequence.h"
#include "caors/meta/cap/set.h"
#include "caors/meta/cap/variant.h"
#include "caors/meta/capability_facade.h"
#include "caors/meta/method.h"
#include "caors/meta/property.h"
#include "caors/meta/property_accessor.h"
#include "caors/meta/registry.h"
#include "caors/meta/value/any.h"
#include "caors/meta/value/view_factory.h"
#include "caors/registration.h"
#include "caors/serialization/codec.h"
#include "caors/serialization/schema_query.h"
#include "fixture.h"

#include <array>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <future>
#include <iostream>
#include <memory>
#include <thread>
#include <utility>

namespace {

struct host_primary_type {};

[[nodiscard]] int fail(const char* message) {
  std::cerr << message << '\n';
  return 1;
}

struct registered_module {
  std::shared_ptr<caors::platform::shared_library> binary;
  std::unique_ptr<caors::meta::registry_layer> layer;
};

// 两个测试 DLL 都向自己的草稿层注册。宿主只发布初始化成功的层。
caors::result<registered_module, std::error_code>
register_module(module_observation& observation, caors::meta::registry& registry,
                const std::filesystem::path& path,
                caors::meta::registry_layer_lifetime lifetime =
                    caors::meta::registry_layer_lifetime::detachable) {
  auto loaded = caors::platform::shared_library::open(path);
  if (!loaded) {
    return caors::unexpected{std::error_code{loaded.error()}};
  }
  auto binary = std::make_shared<caors::platform::shared_library>(std::move(*loaded));
  auto layer = registry.create_layer(
      caors::meta::registry_layer_options{.lifetime = lifetime, .lifetime_owner = binary});
  auto register_types =
      binary->find_function<decltype(&register_fixture_types)>("register_fixture_types");
  if (!register_types) {
    return caors::unexpected{std::make_error_code(std::errc::function_not_supported)};
  }
  if (!register_types(layer->get_registry(), observation)) {
    return caors::unexpected{caors::make_error_code(caors::errc::backend_failure)};
  }
  if (auto status = registry.publish_layer(*layer)) {
    return caors::unexpected{status.code()};
  }
  return registered_module{std::move(binary), std::move(layer)};
}

} // namespace

int main(int argc, char** argv) {
  if (argc != 4) {
    return fail("跨库反射测试需要三个动态库路径");
  }

  module_observation observation;
  caors::meta::registry registry{};
  caors::meta::context registry_context{registry};
  if (caors::registration::type_<host_primary_type>(registry_context,
                                                    "caors.test.plugin.host_primary")
          .commit()) {
    return fail("host primary 类型注册失败");
  }
  {
    auto failure = caors::platform::shared_library::open(argv[3]);
    if (!failure) {
      return fail("无法打开草稿失败测试模块");
    }
    auto draft = registry.create_layer();
    auto register_types =
        failure->find_function<decltype(&register_fixture_types)>("register_fixture_types");
    if (!register_types || register_types(draft->get_registry(), observation) ||
        !draft->get_registry().find_type("caors.test.plugin.failed_draft") ||
        registry.find_type("caors.test.plugin.failed_draft")) {
      return fail("失败前写入的类型未隔离在草稿内");
    }
  }

  const auto host_schema_count = caors::serialization::size(registry_context);
  auto first = register_module(observation, registry, argv[1]);
  if (!first) {
    return fail("首个插件注册失败");
  }
  std::weak_ptr<const void> first_owner = first->binary;
  auto second = register_module(observation, registry, argv[2]);
  if (!second || !registry.find_type("caors.test.plugin.host_primary") ||
      !registry.find_type("caors.test.plugin.reflected")) {
    return fail("host primary 与两个 plugin layer 未能同时发布");
  }
  auto second_type = registry.find_type("caors.test.plugin.second");
  auto second_owned = caors::any::default_construct(second_type);
  auto logical_view = second_owned.ref().capability<caors::serialization::cap::codec>();
  caors::serialization::logical::value_writer output{};
  if (!logical_view || logical_view->write(output.events()))
    return fail("插件逻辑 Codec 写出失败");
  auto logical_value = output.finish();
  if (!logical_value || *logical_value != caors::core::value{std::int64_t{24}})
    return fail("插件逻辑 Codec 写出了错误的值");
  auto second_codec = caors::serialization::find_codec(second_type);
  auto second_codec_view = second_codec.bind(second_owned.ref());
  auto second_value = second_codec_view.make_value({});
  if (!second_type || !second_owned || !second_codec || !second_codec_view || !second_value ||
      !second_value->as_string()) {
    return fail("插件 Codec 生成独立字符串失败");
  }
  second_codec_view = {};
  second_codec = {};

  second_type = {};
  std::weak_ptr<const void> second_owner = second->binary;
  if (registry.detach_layer(*second->layer)) {
    return fail("第二个插件分离或关闭失败");
  }
  if (*logical_view || !logical_view->write(output.events()))
    return fail("已分离插件的逻辑 Codec 仍可调用");
  *logical_view = {};
  second_owned.reset();
  second->layer.reset();
  second->binary.reset();
  if (!second_owner.expired() ||
      *second_value->as_string() != "second-plugin-result-requires-owned-storage" ||
      registry.find_type("caors.test.plugin.second") ||
      !registry.find_type("caors.test.plugin.host_primary")) {
    return fail("第二个插件卸载后 Codec 字符串失效或注册项错误");
  }
  auto reflected = registry.find_type("caors.test.plugin.reflected");
  auto reflected_property = reflected.find_property("value");
  auto reflected_accessor = caors::meta::compile_property_accessor(reflected_property);
  auto reflected_method = reflected.find_method("block");
  auto reflected_overload = reflected_method.single();
  auto reflected_nested = reflected.find_nested("nested");
  const auto* reflected_capability = reflected.get_capability<module_capability>();
  auto owned = caors::any::default_construct(reflected);
  auto object = owned.ref();
  auto bound_sequence = object.get_type()
                            .find_property("values")
                            .get_ref(object)
                            .capability<caors::meta::cap::sequence>();
  if (!bound_sequence)
    return fail("无法绑定序列");
  auto sequence = std::move(*bound_sequence);
  auto bound_set =
      object.get_type().find_property("tags").get_ref(object).capability<caors::meta::cap::set>();
  if (!bound_set)
    return fail("无法绑定 set");
  auto set = std::move(*bound_set);
  auto bound_associative = object.get_type()
                               .find_property("lookup")
                               .get_ref(object)
                               .capability<caors::meta::cap::associative>();
  if (!bound_associative)
    return fail("无法绑定 map");
  auto associative = std::move(*bound_associative);
  auto key_iterator = set.begin();
  auto map_iterator = associative.begin();
  auto pair = caors::meta::make_pair_view(object.get_type().find_property("pair").get_ref(object));
  auto tuple =
      caors::meta::make_tuple_view(object.get_type().find_property("tuple").get_ref(object));
  auto bound_variant = object.get_type()
                           .find_property("variant")
                           .get_ref(object)
                           .capability<caors::meta::cap::variant>();
  if (!bound_variant)
    return fail("无法绑定 variant");
  auto variant = std::move(*bound_variant);
  auto variant_value = variant.value();
  auto optional = object.get_type()
                      .find_property("optional")
                      .get_ref(object)
                      .capability<caors::meta::cap::optional>();
  if (!optional)
    return fail("无法绑定 optional");
  auto optional_value = optional->value();
  auto bound_enum = object.get_type()
                        .find_property("enum")
                        .get_ref(object)
                        .capability<caors::meta::cap::enumeration>();
  if (!bound_enum)
    return fail("无法绑定枚举");
  auto enum_value = std::move(*bound_enum);
  const caors::string_name category_key{"category"};
  if (const auto* category = reflected.metadata().find(category_key);
      !category || !category->as_string() || *category->as_string() != "fixture")
    return fail("宿主未读到插件登记的命名元数据");
  auto schema = caors::serialization::find_schema(reflected);
  if (caors::serialization::size(registry_context) <= host_schema_count)
    return fail("已发布插件的 Schema 未计入宿主注册表");
  auto proxy_facade = reflected.capability<module_proxy_capability>();
  auto proxy_result = owned.ref().capability<module_proxy_capability>();
  if (!proxy_result)
    return fail("插件 Proxy 绑定失败");
  auto typed_proxy = std::move(*proxy_result);
  auto proxy_capability = reflected.get_capability<module_proxy_capability>();
  auto proxy_view = owned.ref().get_capability<module_proxy_capability>();
  auto reflected_object = registry.find_type("caors.test.plugin.object");
  caors::tracking_resource object_resource{&caors::get_system_memory_resource()};
  auto created_owner = reflected_object.create_owned(caors::meta::construction_source::factory, {},
                                                     &object_resource);
  auto factory_owned = reflected.create_owned(caors::meta::construction_source::factory);
  int constructor_input = 88;
  std::array<caors::argument, 1> constructor_arguments{caors::arg(constructor_input)};
  auto constructor_owned = reflected.create_owned(
      caors::meta::construction_source::constructor,
      std::span<const caors::argument>{constructor_arguments.data(), constructor_arguments.size()});
  const int* constructed_value = reflected_property.get_ref(constructor_owned.ref()).try_get<int>();
  auto codec = caors::serialization::find_codec(reflected);
  auto codec_view = codec.bind(owned.ref());
  const auto codec_value = codec_view.make_value(caors::serialization::context{});
  if (!reflected || !reflected_property || !reflected_accessor || !reflected_method ||
      !reflected_overload || reflected_method.overload_count() != 1 || !reflected_nested ||
      reflected_nested.name() != "caors.test.plugin.nested" || reflected_capability == nullptr ||
      reflected_capability->value != 73 || !owned || !object ||
      !object.get_type().find_property("value") || !sequence || sequence.size() != 3 ||
      !factory_owned || !set || set.size() != 2 || !associative || associative.size() != 1 ||
      !(*key_iterator) || !(*map_iterator).first || !pair ||
      pair.first_ref().try_get<int>() == nullptr || *pair.first_ref().try_get<int>() != 7 ||
      !tuple || tuple.size() != 2 || tuple.element_ref(1).try_get<int>() == nullptr ||
      *tuple.element_ref(1).try_get<int>() != 80 || !variant ||
      variant.index() != std::optional<std::size_t>{0} ||
      variant_value.try_borrow_const().try_get<int>() == nullptr ||
      *variant_value.try_borrow_const().try_get<int>() != 9 || !optional->has_value() ||
      optional_value.try_borrow_const().try_get<int>() == nullptr ||
      *optional_value.try_borrow_const().try_get<int>() != 10 || !created_owner ||
      !reflected_object || !created_owner.get_type().same_context_type(reflected_object) ||
      !enum_value || enum_value.read() != caors::meta::cap::enumeration_number{std::int64_t{12}} ||
      !schema || schema.field_count() != 1 || !schema.has_explicit_fields() || !proxy_capability ||
      !proxy_facade || !typed_proxy || typed_proxy.proxy_value() != 42 || !proxy_view ||
      proxy_view.proxy_value() != 42 || !codec || !reflected.constructible(1) ||
      !constructor_owned || constructed_value == nullptr || *constructed_value != 88 ||
      !codec.can_make_value() || !codec_view || !codec_value) {
    return fail("插件反射类型、方法或能力没有发布");
  }
  observation.destructions.store(0);
  auto invocation = std::async(std::launch::async, [reflected_method, object] {
    return reflected_method.invoke_result_of(object);
  });
  const auto enter_deadline = std::chrono::steady_clock::now() + std::chrono::seconds{2};
  while (!observation.entered.load(std::memory_order_acquire) &&
         std::chrono::steady_clock::now() < enter_deadline) {
    std::this_thread::yield();
  }
  if (!observation.entered.load(std::memory_order_acquire)) {
    observation.release.store(true, std::memory_order_release);
    (void)invocation.get();
    return fail("插件 method 没有进入 in-flight 状态");
  }
  if (registry.detach_layer(*first->layer) ||
      caors::serialization::size(registry_context) != host_schema_count ||
      first->layer->in_flight_calls() == 0 || registry.find_type("caors.test.plugin.reflected") ||
      reflected || reflected_property || reflected_accessor || reflected_method ||
      reflected_overload || reflected_nested || owned || object ||
      reflected.create_owned(caors::meta::construction_source::factory) || factory_owned ||
      constructor_owned || codec || codec.can_make_value() || codec.can_read() ||
      codec.can_write() || codec_view || codec_view.make_value({}) || reflected_object ||
      created_owner || enum_value || schema || schema.raw() != nullptr ||
      schema.field_at(0) != nullptr || caors::serialization::find_schema(reflected) ||
      reflected.metadata().find(category_key) || proxy_capability || proxy_facade || typed_proxy ||
      typed_proxy.proxy_value() != 0 || proxy_view || sequence || set || associative ||
      *key_iterator || (*map_iterator).first || key_iterator != set.end() || pair || tuple ||
      variant || variant_value.available() || optional->valid() || optional_value.available()) {
    observation.release.store(true, std::memory_order_release);
    (void)invocation.get();
    return fail("detach 后 registry 句柄失效或已绑定容器 view 保活异常");
  }
  observation.release.store(true, std::memory_order_release);
  if (!invocation.get()) {
    return fail("detach 前已进入的 method 没有安全完成");
  }
  invocation = {};
  if (first->layer->in_flight_calls() != 0) {
    return fail("调用返回后在途计数未归零");
  }
  first->layer.reset();
  first->binary.reset();
  if (first_owner.expired()) {
    return fail("旧视图与擦除值未能保活动态库");
  }
  object = {};
  sequence = {};
  key_iterator = {};
  map_iterator = {};
  set = {};
  associative = {};
  pair = {};
  tuple = {};
  variant_value = {};
  variant = {};
  optional_value = {};
  *optional = {};
  enum_value = {};
  schema = {};
  proxy_capability = {};
  proxy_view = {};
  typed_proxy = {};
  proxy_facade = {};
  codec_view = {};
  codec = {};
  constructor_owned.reset();
  factory_owned.reset();
  owned.reset();
  if (observation.destructions.load() != 3) {
    return fail("detach 后 owning value 没有在 DLL 保活期间安全析构");
  }
  reflected_property = {};
  reflected_accessor = {};
  reflected_method = {};
  reflected_overload = {};
  reflected_nested = {};
  reflected_object = {};
  reflected = {};
  // 旧视图均已释放，只有尚待析构的对象持有模块代码。
  if (first_owner.expired() || observation.object_destructions.load() != 0 ||
      object_resource.statistics().bytes_in_use == 0) {
    return fail("对象释放前未保活动态库或原始分配");
  }
  created_owner.reset();
  if (observation.object_destructions.load() != 1 ||
      object_resource.statistics().bytes_in_use != 0 || !first_owner.expired()) {
    return fail("最后一个工厂对象释放后析构次数、资源余额或动态库寿命有误");
  }

  auto failed = register_module(observation, registry, argv[3]);
  if (failed || failed.error() != caors::errc::backend_failure ||
      registry.find_type("caors.test.plugin.failed_draft")) {
    return fail("初始化失败的草稿污染了主注册表或错误原因丢失");
  }

  auto concurrent = register_module(observation, registry, argv[1]);
  if (!concurrent) {
    return fail("无法为并发查询测试重新加载插件");
  }
  std::atomic<bool> stop_queries{false};
  std::atomic<std::size_t> valid_queries{0};
  std::atomic<std::size_t> absent_queries{0};
  auto querying = std::async(std::launch::async, [&] {
    while (!stop_queries.load(std::memory_order_acquire)) {
      if (registry.find_type("caors.test.plugin.reflected")) {
        valid_queries.fetch_add(1, std::memory_order_relaxed);
      } else {
        absent_queries.fetch_add(1, std::memory_order_relaxed);
      }
    }
  });
  const auto query_deadline = std::chrono::steady_clock::now() + std::chrono::seconds{2};
  while (valid_queries.load(std::memory_order_acquire) == 0 &&
         std::chrono::steady_clock::now() < query_deadline) {
    std::this_thread::yield();
  }
  const caors::error detached = registry.detach_layer(*concurrent->layer);
  while (absent_queries.load(std::memory_order_acquire) == 0 &&
         std::chrono::steady_clock::now() < query_deadline) {
    std::this_thread::yield();
  }
  stop_queries.store(true, std::memory_order_release);
  querying.get();
  if (valid_queries.load(std::memory_order_acquire) == 0 ||
      absent_queries.load(std::memory_order_acquire) == 0 || detached) {
    return fail("并发查询没有一致观察 publish/detach snapshot");
  }
  concurrent->layer.reset();
  concurrent->binary.reset();

  caors::meta::registry pinned_registry{};
  auto pinned = register_module(observation, pinned_registry, argv[1],
                                caors::meta::registry_layer_lifetime::pinned_process);
  if (!pinned ||
      pinned_registry.detach_layer(*pinned->layer) != caors::meta::registration_errc::unsupported ||
      !pinned_registry.find_type("caors.test.plugin.reflected")) {
    return fail("固定层未能保持插件注册或拒绝提前分离");
  }

  return 0;
}
