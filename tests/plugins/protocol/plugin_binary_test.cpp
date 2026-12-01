// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/plugins/plugin_binary.h"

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
#include "caors/plugins/plugin_host.h"
#include "caors/registration.h"
#include "caors/serialization/codec.h"
#include "caors/serialization/type_schema.h"
#include "plugin_protocol_test_extension.h"

#include <array>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <future>
#include <iostream>
#include <memory>
#include <string>
#include <thread>
#include <utility>

namespace {

struct host_primary_type {};

[[nodiscard]] int fail(const char* message) {
  std::cerr << message << '\n';
  return 1;
}

void CAORS_PLUGIN_CALL capture_log(void* context, std::uint32_t, const char* message,
                                   std::size_t size) {
  static_cast<std::string*>(context)->assign(message, size);
}

struct registered_module {
  std::shared_ptr<caors::plugins::plugin_binary> binary;
  std::unique_ptr<caors::meta::registry_layer> layer;
};

// 两个测试 DLL 都向自己的草稿层注册。宿主只发布初始化成功的层。
caors::result<registered_module>
register_module(caors::plugins::plugin_host& host, caors::meta::registry& registry,
                const std::filesystem::path& path,
                caors::meta::registry_layer_lifetime lifetime =
                    caors::meta::registry_layer_lifetime::detachable) {
  auto loaded = caors::plugins::plugin_binary::load(path, &host.abi());
  if (!loaded) {
    return caors::fail<registered_module>(loaded.error());
  }
  auto binary = std::make_shared<caors::plugins::plugin_binary>(std::move(*loaded));
  auto layer = registry.create_layer(
      caors::meta::registry_layer_options{.lifetime = lifetime, .lifetime_owner = binary});
  void* owner = binary->owner_token();
  if (const auto status = host.bind_registration_context(owner, &layer->get_registry())) {
    return caors::fail<registered_module>(status);
  }
  auto status = binary->initialize();
  host.unbind_registration_context(owner);
  if (!status) {
    status = registry.publish_layer(*layer);
  }
  if (status) {
    (void)binary->shutdown();
    host.remove_services(owner);
    return caors::fail<registered_module>(status);
  }
  return caors::ok(registered_module{std::move(binary), std::move(layer)});
}

} // namespace

int main(int argc, char** argv) {
  if (argc != 8) {
    return fail("插件协议测试需要七个动态库路径");
  }

  caors::plugins::plugin_host host{};
  std::string log_message{};
  host.set_log(&capture_log, &log_message);
  caors::plugins::plugin_build_compatibility_diagnostic build_diagnostic;
  auto good_result = caors::plugins::plugin_binary::load(argv[1], &host.abi(), &build_diagnostic);
  if (!good_result) {
    std::cerr << "加载错误=" << static_cast<int>(good_result.error().value())
              << ", 构建差异=" << static_cast<unsigned>(build_diagnostic.mismatches)
              << ", 宿主编译器=" << build_diagnostic.host.compiler_version
              << ", 插件编译器=" << build_diagnostic.plugin.compiler_version << '\n';
    return fail("无法加载有效插件");
  }
  auto plugin = std::make_shared<caors::plugins::plugin_binary>(std::move(*good_result));
  if (!plugin->valid() || plugin->state() != caors::plugins::plugin_state::loaded ||
      plugin->path() != std::filesystem::path{argv[1]} ||
      plugin->descriptor().name != "caors.test.good" ||
      plugin->descriptor().display_name != "CAORS 测试插件" ||
      plugin->descriptor().plugin_version != caors::version{1, 2, 3} ||
      log_message != "插件已协商宿主扩展") {
    return fail("有效插件描述信息不正确");
  }

  if (plugin->start().value() != caors::errc::invalid_argument || plugin->initialize() ||
      plugin->state() != caors::plugins::plugin_state::initialized || plugin->start() ||
      plugin->state() != caors::plugins::plugin_state::running) {
    return fail("插件初始化或启动状态转换失败");
  }

  const auto* answer = static_cast<const int*>(plugin->get_extension("caors.test.answer", 1));
  if (answer == nullptr || *answer != 42 ||
      plugin->get_extension("caors.test.answer", 2) != nullptr) {
    return fail("插件 extension 查询失败");
  }

  if (plugin->shutdown().value() != caors::errc::invalid_argument || plugin->stop() ||
      plugin->state() != caors::plugins::plugin_state::stopped || plugin->shutdown() ||
      plugin->state() != caors::plugins::plugin_state::loaded) {
    return fail("插件停止或关闭状态转换失败");
  }

  caors::meta::registry registry{};
  caors::meta::context registry_context{registry};
  if (caors::registration::type_<host_primary_type>(registry_context,
                                                    "caors.test.plugin.host_primary")
          .commit()) {
    return fail("host primary 类型注册失败");
  }
  std::weak_ptr<const void> module_owner = plugin;
  auto layer = registry.create_layer(caors::meta::registry_layer_options{.lifetime_owner = plugin});
  plugin.reset();
  if (module_owner.expired() || *answer != 42) {
    return fail("注册层未保活动态库");
  }
  layer.reset();
  if (!module_owner.expired()) {
    return fail("注册层释放后仍持有动态库");
  }

  const auto bad_abi = caors::plugins::plugin_binary::load(argv[3]);
  if (bad_abi || bad_abi.error() !=
                     caors::error{caors::error_domain::plugins, caors::errc::inconsistent_type}) {
    return fail("不兼容插件 ABI 没有被拒绝");
  }

  const auto missing_entry = caors::plugins::plugin_binary::load(argv[4]);
  if (missing_entry ||
      missing_entry.error() != caors::error{caors::error_domain::plugins, caors::errc::not_found}) {
    return fail("缺少入口的动态库没有被拒绝");
  }

  auto failure_result = caors::plugins::plugin_binary::load(argv[5], &host.abi());
  if (!failure_result) {
    return fail("无法加载生命周期失败插件");
  }
  {
    auto failure = std::make_shared<caors::plugins::plugin_binary>(std::move(*failure_result));
    auto draft =
        registry.create_layer(caors::meta::registry_layer_options{.lifetime_owner = failure});
    if (host.bind_registration_context(failure->owner_token(), &draft->get_registry())) {
      return fail("失败插件未取得独立草稿");
    }
    const auto status = failure->initialize();
    host.unbind_registration_context(failure->owner_token());
    if (!status || failure->state() != caors::plugins::plugin_state::failed ||
        !draft->get_registry().find_type("caors.test.plugin.failed_draft") ||
        registry.find_type("caors.test.plugin.failed_draft") || failure->shutdown()) {
      return fail("失败前写入的类型未隔离在草稿内或插件无法关闭");
    }
  }

  caors::plugins::plugin_build_compatibility_diagnostic incompatible_diagnostic{};
  const auto incompatible_build =
      caors::plugins::plugin_binary::load(argv[6], nullptr, &incompatible_diagnostic);
  if (incompatible_build ||
      incompatible_build.error() !=
          caors::error{caors::error_domain::plugins, caors::errc::inconsistent_type} ||
      !caors::plugins::has_mismatch(incompatible_diagnostic.mismatches,
                                    caors::plugins::plugin_build_mismatch::crt_mode) ||
      incompatible_diagnostic.host.crt_mode == incompatible_diagnostic.plugin.crt_mode) {
    return fail("构建环境不兼容插件没有被拒绝");
  }

  caors::plugins::plugin_build_compatibility_diagnostic missing_build_diagnostic{};
  const auto missing_build =
      caors::plugins::plugin_binary::load(argv[7], nullptr, &missing_build_diagnostic);
  if (missing_build ||
      missing_build.error() !=
          caors::error{caors::error_domain::plugins, caors::errc::inconsistent_type} ||
      missing_build_diagnostic.mismatches !=
          caors::plugins::plugin_build_mismatch::missing_build_extension) {
    return fail("缺失 build extension 的插件没有被拒绝或诊断不正确");
  }

  auto first = register_module(host, registry, argv[1]);
  if (!first) {
    return fail("首个插件注册失败");
  }
  std::weak_ptr<const void> first_owner = first->binary;
  auto second = register_module(host, registry, argv[2]);
  if (!second || first->binary->descriptor().id == second->binary->descriptor().id ||
      !registry.find_type("caors.test.plugin.host_primary") ||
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
  if (registry.detach_layer(*second->layer) || second->binary->shutdown()) {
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
  const auto* reflected_capability = reflected.get_capability<caors_plugin_protocol_capability>();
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
  auto proxy_capability = reflected.get_capability<caors_plugin_protocol_proxy_capability>();
  auto proxy_view = owned.ref().get_capability<caors_plugin_protocol_proxy_capability>();
  auto reflected_object = registry.find_type("caors.test.plugin.object");
  auto object_factory =
      reflected_object.get_capability<caors::objects::object_factory_capability>();
  caors::object* created_object = object_factory.try_create();
  const caors::object_handle created_handle{
      created_object != nullptr ? created_object->id() : caors::object_id{},
      created_object != nullptr ? created_object->type_id() : caors::type_id{}};
  const bool pointer_round_trip = created_object != nullptr && pointer.set(created_object) &&
                                  pointer.get() == created_object && pointer.set(nullptr) &&
                                  pointer.get() == nullptr;
  const bool handle_round_trip =
      created_object != nullptr && handle.set(created_handle) && handle.get() == created_handle;
  const bool object_destroyed = created_object != nullptr && object_factory.destroy(created_object);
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
  const auto* control =
      static_cast<const caors_plugin_protocol_test_extension*>(first->binary->get_extension(
          CAORS_PLUGIN_PROTOCOL_TEST_EXTENSION_ID, CAORS_PLUGIN_PROTOCOL_TEST_EXTENSION_VERSION));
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
      !object_factory || !object_factory.constructible() || !pointer_round_trip ||
      !handle_round_trip || !object_destroyed || !enum_value ||
      enum_value.to_i64() != std::optional<std::int64_t>{12} || !schema ||
      schema.field_count() != 1 || !schema.has_explicit_fields() || !proxy_capability ||
      !proxy_view || proxy_view.proxy_value() != 42 || !codec || !constructor ||
      constructor.argument_count() != 1 || !constructor_owned || constructed_value == nullptr ||
      *constructed_value != 88 || !codec.can_make_value() || !codec_view || !codec_value ||
      control == nullptr || control->struct_size < sizeof(caors_plugin_protocol_test_extension) ||
      first->binary->start() || first->binary->state() != caors::plugins::plugin_state::running) {
    return fail("插件反射类型、method 或测试控制扩展没有发布");
  }
  // 服务使用插件 ABI 的 owner；关闭后即使 registry 层仍被旧视图持有也必须撤销。
  const auto service_id = caors::guid::parse("424d823f-d793-4870-b7b0-0432e8e539a1");
  if (!service_id || host.publish_service(*service_id, 1, control, control->context) ||
      host.find_service(*service_id, 1, 1) != control) {
    return fail("无法为插件 owner 注册测试服务");
  }
  control->reset(control->context);
  auto invocation = std::async(std::launch::async, [reflected_method, object] {
    return reflected_method.invoke_result_of(object);
  });
  const auto enter_deadline = std::chrono::steady_clock::now() + std::chrono::seconds{2};
  while (control->entered(control->context) == 0 &&
         std::chrono::steady_clock::now() < enter_deadline) {
    std::this_thread::yield();
  }
  if (control->entered(control->context) == 0) {
    control->release(control->context);
    (void)invocation.get();
    return fail("插件 method 没有进入 in-flight 状态");
  }
  // 先关闭新入口；已经进入插件的调用仍可完成，并保留所需服务到它返回。
  if (host.remove_services(first->binary->owner_token()) != 1 ||
      host.find_service(*service_id, 1, 1) != nullptr || registry.detach_layer(*first->layer) ||
      first->layer->in_flight_calls() == 0 || registry.find_type("caors.test.plugin.reflected") ||
      reflected || reflected_property || reflected_accessor || reflected_method ||
      reflected_overload || reflected_nested || owned || object || object_facade || factory ||
      factory_owned || constructor || constructor_owned || codec || codec_view ||
      reflected_object || object_factory || pointer || handle || enum_value || schema ||
      schema.raw() != nullptr || proxy_capability || proxy_view || sequence || set || associative ||
      pair || tuple || variant || indirect) {
    control->release(control->context);
    (void)invocation.get();
    return fail("detach 后 registry 句柄失效或已绑定容器 view 保活异常");
  }
  control->release(control->context);
  if (!invocation.get()) {
    return fail("detach 前已进入的 method 没有安全完成");
  }
  invocation = {};
  if (first->layer->in_flight_calls() != 0 || first->binary->stop() || first->binary->shutdown()) {
    return fail("在途调用返回后插件未能停止并关闭");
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
  if (control->destructions(control->context) != 3) {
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
  if (!first_owner.expired()) {
    return fail("最后一个旧视图释放后仍持有动态库");
  }

  auto failed = register_module(host, registry, argv[5]);
  if (failed || failed.error().value() != caors::errc::backend_failure ||
      registry.find_type("caors.test.plugin.failed_draft")) {
    return fail("初始化失败的草稿污染了主注册表或错误原因丢失");
  }

  auto concurrent = register_module(host, registry, argv[1]);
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
      absent_queries.load(std::memory_order_acquire) == 0 || detached ||
      concurrent->binary->shutdown()) {
    return fail("并发查询没有一致观察 publish/detach snapshot");
  }
  concurrent->layer.reset();
  concurrent->binary.reset();

  caors::meta::registry pinned_registry{};
  auto pinned = register_module(host, pinned_registry, argv[1],
                                caors::meta::registry_layer_lifetime::pinned_process);
  if (!pinned || pinned_registry.detach_layer(*pinned->layer).value() != caors::errc::unsupported ||
      !pinned_registry.find_type("caors.test.plugin.reflected") || pinned->binary->shutdown()) {
    return fail("固定层未能保持插件注册或拒绝提前分离");
  }

  return 0;
}
