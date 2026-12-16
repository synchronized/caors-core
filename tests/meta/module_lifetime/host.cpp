// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/error.h"
#include "caors/platform/shared_library.h"
#include "caors/serialization/metadata.h"

#include "caors/memory/tracking.h"
#include "caors/meta/cap/associative.h"
#include "caors/meta/cap/enumeration.h"
#include "caors/meta/cap/optional.h"
#include "caors/meta/cap/sequence.h"
#include "caors/meta/cap/set.h"
#include "caors/meta/cap/tuple.h"
#include "caors/meta/cap/variant.h"
#include "caors/meta/method.h"
#include "caors/meta/property.h"
#include "caors/meta/registration.h"
#include "caors/meta/registry.h"
#include "caors/meta/value/any.h"
#include "caors/serialization/cap/codec.h"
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

bool register_module(caors::shared_library& binary, caors::meta::registry_builder& registry,
                     module_observation& observation) {
  auto entry = binary.find_function<decltype(&register_fixture_types)>("register_fixture_types");
  return entry && entry(registry, observation);
}

} // namespace

int main(int argc, char** argv) {
  if (argc != 4) {
    return fail("跨库反射测试需要三个动态库路径");
  }

  module_observation observation{caors::declare_shared_type<module_category>(),
                                 caors::declare_shared_type<module_capability>(),
                                 caors::declare_shared_type<module_proxy_capability>()};
  // 宿主持有模块，确保所有注册记录、借用视图与对象先于 DLL 销毁。
  auto first = caors::shared_library::open(argv[1]);
  auto second = caors::shared_library::open(argv[2]);
  auto failure = caors::shared_library::open(argv[3]);
  if (!first || !second || !failure)
    return fail("无法加载跨库反射测试模块");
  caors::meta::registry_builder draft{};
  if (draft.type<host_primary_type>("caors.test.plugin.host_primary").commit().failed()) {
    return fail("host primary 类型注册失败");
  }
  if (!register_module(*first, draft, observation) || !register_module(*second, draft, observation))
    return fail("模块登记失败");
  auto owner = draft.build();
  if (!owner || !owner->resolve("caors.test.plugin.host_primary"))
    return fail("宿主和两个模块的注册结果未能一起冻结");

  const auto& registry = **owner;
  {
    caors::meta::registry_builder candidate;
    if (register_module(*failure, candidate, observation))
      return fail("失败模块意外登记成功");
    const auto isolated = candidate.build();
    if (!isolated || !isolated->resolve("caors.test.plugin.failed_draft") ||
        registry.find_type("caors.test.plugin.failed_draft"))
      return fail("失败候选的注册内容未隔离");
  }
  auto second_type = registry.find_type("caors.test.plugin.second");
  auto second_owned = caors::meta::make_any(second_type);
  auto logical_view = second_owned.borrow().capability<caors::serialization::cap::codec>();
  caors::serialization::value_writer output{};
  if (!logical_view || logical_view->write(output.events()).failed())
    return fail("插件逻辑 Codec 写出失败");
  auto second_value = output.finish();
  if (!second_value || !second_value->as_string())
    return fail("插件 Codec 生成独立字符串失败");
  if (!second_type.metadata().find<caors::serialization::record>())
    return fail("宿主未读到第二个插件的记录注解");
  if (*second_value->as_string() != "second-plugin-result-requires-owned-storage")
    return fail("第二个模块返回的字符串内容错误");
  caors::tracking_resource object_resource{&caors::default_resource()};
  {
    auto reflected = registry.find_type("caors.test.plugin.reflected");
    auto reflected_property = reflected.find_property("value");
    auto reflected_method = reflected.find_overloads("block");
    auto reflected_overload = reflected_method.single();
    auto reflected_nested = reflected.find_nested("nested");
    const auto* reflected_capability = reflected.metadata().find<module_capability>();
    auto owned = caors::meta::make_any(reflected);
    auto object = owned.borrow();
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
    auto pair = object.get_type()
                    .find_property("pair")
                    .get_ref(object)
                    .capability<caors::meta::cap::tuple>()
                    .value();
    auto tuple = object.get_type()
                     .find_property("tuple")
                     .get_ref(object)
                     .capability<caors::meta::cap::tuple>()
                     .value();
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
    const auto* category = reflected.metadata().find<module_category>();
    if (!category || category->text != "fixture")
      return fail("宿主未读到插件登记的分类注解");
    auto record_metadata = [&] {
      return reflected.metadata().find<caors::serialization::record>();
    };
    if (!reflected_property.metadata().find<caors::serialization::field>())
      return fail("宿主未读到已发布插件的字段注解");
    auto proxy_facade = reflected.capability<module_proxy_capability>();
    auto proxy_result = owned.borrow().capability<module_proxy_capability>();
    if (!proxy_result)
      return fail("插件 Proxy 绑定失败");
    auto typed_proxy = std::move(*proxy_result);
    auto reflected_object = registry.find_type("caors.test.plugin.object");
    const auto object_factory =
        reflected_object.constructions().match(caors::meta::construction_source::factory);
    const auto default_constructor =
        reflected.constructions().match(caors::meta::construction_source::constructor);
    if (!object_factory || !default_constructor)
      return fail("未找到插件登记的对象工厂或无参构造");
    auto created_owner = object_factory.value().invoke(reflected_object, {}, &object_resource);
    auto default_owned = default_constructor.value().invoke(reflected);
    const auto integer_type = caors::meta::resolve<int>(registry);
    const auto plugin_type = reflected_property.get_type();
    if (plugin_type.name() != "i32" ||
        plugin_type.stable_id() != caors::declared_stable_type_id<std::int32_t>() ||
        integer_type.stable_id() != plugin_type.stable_id())
      return fail("插件属性与宿主构造实参的标量身份不一致");
    int constructor_input = 88;
    std::array<caors::argument, 1> constructor_arguments{caors::meta::arg(
        caors::meta::make_any_ref(integer_type, constructor_input))};
    const auto constructor = reflected.constructions().match(
        caors::meta::construction_source::constructor, constructor_arguments);
    if (!constructor)
      return fail("未找到匹配实参的插件构造签名");
    auto constructor_owned = constructor.value().invoke(reflected, constructor_arguments);
    if (!constructor_owned)
      return fail("本代构造参数未能创建模块对象");
    const int* constructed_value =
        reflected_property.get_ref(constructor_owned->borrow()).try_cast<const int>();
    if (reflected_property.get_ref_unchecked(constructor_owned->borrow().data()).data() !=
        constructed_value)
      return fail("直接借用与校验宿主后借用的插件属性地址不一致");
    auto codec = reflected.capability<caors::serialization::cap::codec>();
    auto codec_view = owned.borrow().capability<caors::serialization::cap::codec>();
    caors::serialization::value_writer encoded{};
    if (!codec_view || codec_view->write(encoded.events()).failed())
      return fail("插件 Codec 写出整数失败");
    const auto codec_value = encoded.finish();
    if (!reflected || !reflected_property || !reflected_method || !reflected_overload ||
        reflected_method.overloads().size() != 1 || !reflected_nested ||
        reflected_nested.name() != "caors.test.plugin.nested" || reflected_capability == nullptr ||
        reflected_capability->value != 73 || !owned || !object ||
        !object.get_type().find_property("value") || !sequence || sequence.size() != 3 ||
        !default_owned || !set || set.size() != 2 || !associative || associative.size() != 1 ||
        !(*key_iterator) || !(*map_iterator).first || !pair ||
        pair.at(0).try_cast<const int>() == nullptr || *pair.at(0).try_cast<const int>() != 7 ||
        !tuple || tuple.size() != 2 || tuple.at(1).try_cast<const int>() == nullptr ||
        *tuple.at(1).try_cast<const int>() != 80 || !variant ||
        variant.index() != std::optional<std::size_t>{0} ||
        variant_value.try_borrow_const().try_cast<const int>() == nullptr ||
        *variant_value.try_borrow_const().try_cast<const int>() != 9 || !optional->has_value() ||
        optional_value.try_borrow_const().try_cast<const int>() == nullptr ||
        *optional_value.try_borrow_const().try_cast<const int>() != 10 || !created_owner ||
        !reflected_object || !created_owner->get_type().same_context_type(reflected_object) ||
        !enum_value ||
        enum_value.read() != caors::meta::cap::enumeration_number{std::int64_t{12}} ||
        !record_metadata() ||
        record_metadata()->policy != caors::serialization::record_policy::explicit_only ||
        !proxy_facade || !typed_proxy || typed_proxy.proxy_value() != 42 || !codec ||
        constructed_value == nullptr || *constructed_value != 88 || !codec.can_write() ||
        !codec_value || *codec_value != caors::value{std::int64_t{42}}) {
      return fail("插件反射类型、方法或能力没有发布");
    }
    observation.destructions.store(0);
    auto invocation = std::async(
        std::launch::async, [reflected_method, object] { return reflected_method.invoke(object); });
    const auto enter_deadline = std::chrono::steady_clock::now() + std::chrono::seconds{2};
    while (!observation.entered.load(std::memory_order_acquire) &&
           std::chrono::steady_clock::now() < enter_deadline) {
      std::this_thread::yield();
    }
    if (!observation.entered.load(std::memory_order_acquire)) {
      observation.release.store(true, std::memory_order_release);
      (void)invocation.get();
      return fail("跨库方法未按时开始执行");
    }
    observation.release.store(true, std::memory_order_release);
    if (!invocation.get())
      return fail("跨库方法调用失败");
  }
  if (observation.destructions.load() != 3)
    return fail("模块反射对象的析构次数错误");
  if (observation.object_destructions.load() != 1 || object_resource.statistics().bytes_in_use != 0)
    return fail("工厂对象未正确析构或归还原始分配");
  return 0;
}
