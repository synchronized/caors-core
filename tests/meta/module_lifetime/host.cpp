// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/error.h"
#include "caors/platform/shared_library.h"

#include "caors/memory/tracking.h"
#include "caors/meta/capability_facade.h"
#include "caors/meta/instance.h"
#include "caors/meta/property.h"
#include "caors/meta/property_accessor.h"
#include "caors/meta/registry.h"
#include "caors/meta/value/any.h"
#include "caors/meta/value/associative_view.h"
#include "caors/meta/value/capabilities.h"
#include "caors/meta/value/enum_view.h"
#include "caors/meta/value/indirect_view.h"
#include "caors/meta/value/pair_view.h"
#include "caors/meta/value/sequence_view.h"
#include "caors/meta/value/set_view.h"
#include "caors/meta/value/tuple_view.h"
#include "caors/meta/value/variant_view.h"
#include "caors/object.h"
#include "caors/registration.h"
#include "caors/serialization/codec.h"
#include "caors/serialization/type_schema.h"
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
  auto second_codec = caors::serialization::find_codec(second_type);
  auto second_codec_view = second_codec.bind(second_owned.ref());
  caors::tracking_resource result_tracking{&caors::get_system_memory_resource()};
  caors::serialization::context serialization_context{};
  serialization_context.resolvers.memory.result_resource = &result_tracking;
  auto second_value = second_codec_view.make_value(serialization_context);
  if (!second_type || !second_owned || !second_codec || !second_codec_view || !second_value ||
      second_value->resource() != &result_tracking ||
      result_tracking.statistics().bytes_in_use == 0) {
    return fail("多 plugin layer 场景没有使用调用方 result resource");
  }
  second_value = {};
  second_codec_view = {};
  second_codec = {};
  second_owned.reset();
  second_type = {};
  std::weak_ptr<const void> second_owner = second->binary;
  if (registry.detach_layer(*second->layer)) {
    return fail("第二个插件分离或关闭失败");
  }
  second->layer.reset();
  second->binary.reset();
  if (!second_owner.expired() || result_tracking.statistics().bytes_in_use != 0 ||
      registry.find_type("caors.test.plugin.second") ||
      !registry.find_type("caors.test.plugin.host_primary")) {
    return fail("第二个 plugin layer 卸载或 result resource 释放失败");
  }
  auto reflected = registry.find_type("caors.test.plugin.reflected");
  auto reflected_property = reflected.find_property("value");
  auto reflected_accessor = caors::meta::compile_property_accessor(reflected_property);
  auto reflected_method = reflected.find_method("block");
  auto reflected_overload = reflected_method.single();
  auto reflected_nested = reflected.find_nested("nested");
  const auto* reflected_capability = reflected.get_capability<module_capability>();
  auto owned = caors::any::default_construct(reflected);
  caors::meta::instance object{owned.ref()};
  caors::objects::object_view object_facade{owned.ref()};
  auto sequence = object.get_ref("values").get_capability<caors::meta::sequence_capability>();
  auto set = object.get_ref("tags").get_capability<caors::meta::set_capability>();
  auto associative = object.get_ref("lookup").get_capability<caors::meta::associative_capability>();
  auto pair = object.get_ref("pair").get_capability<caors::meta::pair_capability>();
  auto tuple = object.get_ref("tuple").get_capability<caors::meta::tuple_capability>();
  auto variant = object.get_ref("variant").get_capability<caors::meta::variant_capability>();
  auto indirect = object.get_ref("optional").get_capability<caors::meta::indirect_capability>();
  auto pointer = object.get_ref("object_pointer").get_capability<caors::objects::ptr_capability>();
  auto handle = object.get_ref("object_handle").get_capability<caors::objects::handle_capability>();
  auto enum_value = object.get_ref("enum").get_capability<caors::meta::enum_capability>();
  auto schema = reflected.get_capability<caors::serialization::schema_capability>();
  auto proxy_capability = reflected.get_capability<module_proxy_capability>();
  auto proxy_view = owned.ref().get_capability<module_proxy_capability>();
  auto reflected_object = registry.find_type("caors.test.plugin.object");
  auto object_factory = reflected_object.get_capability<caors::meta::factory_capability>();
  caors::tracking_resource object_resource{&caors::get_system_memory_resource()};
  auto created_owner = object_factory.construct(&object_resource);
  auto* created_object = static_cast<caors::object*>(registry.upcast(
      reflected_object.id(), caors::meta::id_of<caors::object>(), created_owner.mutable_data()));
  const caors::object_handle created_handle{
      created_object != nullptr ? created_object->id() : caors::object_id{},
      created_object != nullptr ? created_object->type_id() : caors::type_id{}};
  const bool pointer_round_trip = created_object != nullptr && pointer.set(created_object) &&
                                  pointer.get() == created_object && pointer.set(nullptr) &&
                                  pointer.get() == nullptr;
  const bool handle_round_trip =
      created_object != nullptr && handle.set(created_handle) && handle.get() == created_handle;
  auto factory = reflected.get_capability<caors::meta::factory_capability>();
  auto factory_owned = factory.construct();
  auto constructor = reflected.get_capability<caors::meta::constructor_capability>();
  int constructor_input = 88;
  std::array<caors::argument, 1> constructor_arguments{caors::arg(constructor_input)};
  auto constructor_owned = constructor.construct(
      std::span<const caors::argument>{constructor_arguments.data(), constructor_arguments.size()});
  const int* constructed_value =
      reflected_property.get_ref(caors::meta::instance{constructor_owned.ref()}).try_get<int>();
  auto codec = caors::serialization::find_codec(reflected);
  auto codec_view = codec.bind(owned.ref());
  const auto codec_value = codec_view.make_value(caors::serialization::context{});
  if (!reflected || !reflected_property || !reflected_accessor || !reflected_method ||
      !reflected_overload || reflected_method.overload_count() != 1 || !reflected_nested ||
      reflected_nested.name() != "caors.test.plugin.nested" || reflected_capability == nullptr ||
      reflected_capability->value != 73 || !owned || !object || !object_facade ||
      !object_facade.find_property("value") || !sequence ||
      sequence.size() != std::optional<std::size_t>{3} || !factory || !factory_owned || !set ||
      set.size() != std::optional<std::size_t>{2} || !associative ||
      associative.size() != std::optional<std::size_t>{1} || !pair ||
      pair.first_ref().try_get<int>() == nullptr || *pair.first_ref().try_get<int>() != 7 ||
      !tuple || tuple.size() != 2 || tuple.element_ref(1).try_get<int>() == nullptr ||
      *tuple.element_ref(1).try_get<int>() != 80 || !variant ||
      variant.index() != std::optional<std::size_t>{0} ||
      variant.value_ref().try_get<int>() == nullptr || *variant.value_ref().try_get<int>() != 9 ||
      !indirect || !indirect.has_value() || indirect.value_ref().try_get<int>() == nullptr ||
      *indirect.value_ref().try_get<int>() != 10 || !pointer || !handle || !reflected_object ||
      !object_factory || !pointer_round_trip || !handle_round_trip || !enum_value ||
      enum_value.to_i64() != std::optional<std::int64_t>{12} || !schema ||
      schema.field_count() != 1 || !schema.has_explicit_fields() || !proxy_capability ||
      !proxy_view || proxy_view.proxy_value() != 42 || !codec || !constructor ||
      constructor.argument_count() != 1 || !constructor_owned || constructed_value == nullptr ||
      *constructed_value != 88 || !codec.can_make_value() || !codec_view || !codec_value) {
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
  if (registry.detach_layer(*first->layer) || first->layer->in_flight_calls() == 0 ||
      registry.find_type("caors.test.plugin.reflected") || reflected || reflected_property ||
      reflected_accessor || reflected_method || reflected_overload || reflected_nested || owned ||
      object || object_facade || factory || factory_owned || constructor || constructor_owned ||
      codec || codec_view || reflected_object || object_factory || created_owner || pointer ||
      handle || enum_value || schema || schema.raw() != nullptr || proxy_capability || proxy_view ||
      sequence || set || associative || pair || tuple || variant || indirect) {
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
  object_facade = {};
  sequence = {};
  set = {};
  associative = {};
  pair = {};
  tuple = {};
  variant = {};
  indirect = {};
  pointer = {};
  handle = {};
  enum_value = {};
  schema = {};
  proxy_capability = {};
  proxy_view = {};
  factory = {};
  constructor = {};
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
  object_factory = {};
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
