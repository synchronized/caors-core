// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/error.h"
#include "caors/meta/registry_builder.h"
#include "plugin_identity_test_support.h"
#include "shared_capability_adapter.h"

#include "caors/identity/string_name.h"
#include "caors/base/error.h"
#include "caors/identity/type_id.h"
#include "caors/platform/abi_config.h"
#include "caors/platform/shared_library.h"

#include <cstdint>
#include <iostream>
#include <string_view>
#include <thread>
#include <utility>

namespace {

// 只走固定宽度整数的 C 入口，在绑定或调用 C++ 接口前排除配置差异。
bool verify_build(const caors::shared_library& plugin) {
  using probe = std::uint32_t (*)(const std::uint32_t*, std::size_t) noexcept;
  const auto check = plugin.find_function<probe>("caors_test_accepts_build");
  auto words = caors::abi_configuration;
  if (!check || !check(words.data(), words.size()) || check(words.data(), words.size() - 1))
    return false;
  for (auto& value : words) {
    value ^= 1u;
    if (check(words.data(), words.size()))
      return false;
    value ^= 1u;
  }
  return true;
}

[[nodiscard]] int fail(const char* message) {
  std::cerr << message << '\n';
  return 1;
}

} // namespace

int main(int argc, char** argv) {
  const bool reverse_order = argc == 4 && std::string_view{argv[3]} == "--reverse";
  if (argc != 3 && !reverse_order) {
    return fail("插件 identity 测试需要 plugin A 和 plugin B 路径");
  }

  auto first_loaded = caors::shared_library::open(argv[reverse_order ? 2 : 1]);
  auto second_loaded = caors::shared_library::open(argv[reverse_order ? 1 : 2]);
  if (!first_loaded || !second_loaded) {
    return fail("无法加载 identity 测试插件");
  }
  auto plugin_a = std::move(reverse_order ? *second_loaded : *first_loaded);
  auto plugin_b = std::move(reverse_order ? *first_loaded : *second_loaded);

  using namespace caors::tests::plugin_identity;
  using namespace caors;
  if (!verify_build(plugin_a) || !verify_build(plugin_b))
    return fail("插件构建配置检查失败");
  const plugin_keys keys{declare_shared_type<shared_plugin_type>(),
                         declare_shared_type<marker_contract>(),
                         declare_shared_type<late_shared_type>()};
  auto bind = [&](const caors::shared_library& plugin) {
    const auto fn = plugin.find_function<bind_fn>("caors_test_bind");
    return fn && fn(keys);
  };
  if (!keys.value || !keys.contract || !keys.late || !bind(plugin_a) || !bind(plugin_b))
    return fail("插件未能在首次查询前绑定宿主键");
  auto private_id = [](const caors::shared_library& plugin) {
    const auto fn = plugin.find_function<type_id_fn>("caors_test_private_id");
    return fn ? fn() : std::uint64_t{};
  };
  const auto expected = builtin_ids();
  const auto check_scalars = [&](const caors::shared_library& plugin) {
    const auto fn = plugin.find_function<read_scalars_fn>("caors_test_read_scalars");
    scalar_ids actual{};
    caors::type_id character, byte;
    if (!fn)
      return false;
    fn(actual, character, byte);
    return actual == expected && character && byte && character != byte &&
           character != caors::type_id_of<char>() && byte != caors::type_id_of<std::byte>();
  };
  if (!check_scalars(plugin_a) || !check_scalars(plugin_b))
    return fail("模块间规范标量或清单外字符类型的编号不符合约定");
  const auto previous = private_id(plugin_a);
  const auto other = private_id(plugin_b);
  if (!previous || !other || previous == other)
    return fail("两个插件的同名私有类型未取得独立编号");

  const auto host_contract_id = caors::type_id_of<marker_contract>().value();
  const auto initial_a = plugin_a.find_function<type_id_fn>("caors_test_plugin_a_contract_id");
  const auto initial_b = plugin_b.find_function<type_id_fn>("caors_test_plugin_b_contract_id");
  if (!host_contract_id || !initial_a || !initial_b || initial_a() != host_contract_id ||
      initial_b() != host_contract_id) {
    return fail("绑定后取得的能力编号与宿主不一致");
  }

  const auto plugin_a_id = plugin_a.find_function<caors::tests::plugin_identity::type_id_fn>(
      "caors_test_plugin_a_type_id");
  const auto plugin_b_id = plugin_b.find_function<caors::tests::plugin_identity::type_id_fn>(
      "caors_test_plugin_b_type_id");
  if (plugin_a_id == nullptr || plugin_b_id == nullptr) {
    return fail("无法查找 identity 测试插件导出函数");
  }

  std::uint64_t first_id = 0;
  std::uint64_t second_id = 0;
  std::thread first{[&] { first_id = plugin_a_id(); }};
  std::thread second{[&] { second_id = plugin_b_id(); }};
  first.join();
  second.join();

  const std::uint64_t host_id =
      caors::type_id_of<caors::tests::plugin_identity::shared_plugin_type>()
          .value();
  if (first_id == 0 || first_id != second_id || first_id != host_id) {
    return fail("host 与插件没有获得统一的 type_id");
  }

  plugin_a = caors::shared_library{};
  auto reloaded_plugin_a_result = caors::shared_library::open(argv[1]);
  if (!reloaded_plugin_a_result) {
    return fail("无法重新加载 identity 测试插件");
  }
  auto reloaded_plugin_a = std::move(*reloaded_plugin_a_result);
  if (!verify_build(reloaded_plugin_a))
    return fail("重新加载的插件构建配置检查失败");
  const auto current = private_id(reloaded_plugin_a);
  if (!bind(reloaded_plugin_a) || !check_scalars(reloaded_plugin_a) || !current || current == previous || current == other ||
      private_id(plugin_b) != other)
    return fail("插件重新加载时私有编号未换代或影响了仍加载的插件");
  const auto reloaded_plugin_a_id =
      reloaded_plugin_a.find_function<caors::tests::plugin_identity::type_id_fn>(
          "caors_test_plugin_a_type_id");
  if (reloaded_plugin_a_id == nullptr || reloaded_plugin_a_id() != host_id) {
    return fail("插件重新加载后没有复用原 type_id");
  }

  const auto plugin_a_register =
      reloaded_plugin_a.find_function<caors::tests::plugin_identity::register_type_fn>(
          "caors_test_plugin_a_register_type");
  const auto plugin_b_register =
      plugin_b.find_function<caors::tests::plugin_identity::register_type_fn>(
          "caors_test_plugin_b_register_type");
  if (plugin_a_register == nullptr || plugin_b_register == nullptr) {
    return fail("无法查找插件类型注册函数");
  }

  const auto plugin_a_contract_id =
      reloaded_plugin_a.find_function<caors::tests::plugin_identity::type_id_fn>(
          "caors_test_plugin_a_contract_id");
  if (!plugin_a_contract_id || plugin_a_contract_id() != host_contract_id) {
    return fail("模块重新加载后能力编号发生变化");
  }
  // 注册代及其函数表在提供它们的共享库卸载前销毁。
  caors::meta::registry_builder first_builder, second_builder;
  caors::error status;
  plugin_a_register(&first_builder, &status);
  if (status.failed())
    return fail("共享库 A 登记失败");
  plugin_b_register(&first_builder, &status);
  if (status != caors::meta::registration_errc::duplicate_id)
    return fail("同代重复类型未被拒绝");
  plugin_b_register(&second_builder, &status);
  if (status.failed())
    return fail("共享库 B 登记失败");
  auto left_register =
      reloaded_plugin_a.find_function<private_register_fn>("caors_test_register_private");
  auto right_register = plugin_b.find_function<private_register_fn>("caors_test_register_private");
  if (!left_register || !right_register || !left_register(first_builder, "left.local") ||
      !right_register(first_builder, "right.local"))
    return fail("同一注册表无法同时登记两侧私有类型");
  auto a = first_builder.build();
  auto b = second_builder.build();
  if (!a || !b)
    return fail("共享库注册代冻结失败");
  if (a->resolve("left.local").id() != caors::type_id{current} ||
      a->resolve("right.local").id() != caors::type_id{other})
    return fail("按名称查询未返回各插件的私有编号");
  const auto source = a->resolve(plugin_a_stable_id);
  if (!source || !source.same_context_type(a->resolve<shared_plugin_type>()) ||
      source.stable_id() != plugin_a_stable_id || b->resolve(plugin_a_stable_id))
    return fail("插件提供的持久身份未按注册代隔离");

  const auto rebound = b->resolve(source);
  const auto binding = rebound.capability<marker_contract>();
  if (!b->owns(rebound) || a->owns(rebound) || rebound.stable_id() || !binding ||
      binding.read() != 42 || !a->resolve(rebound).same_context_type(source))
    return fail("跨插件重新绑定未采用目标代的身份和能力");

  // 没有登记的第三代只保留原生描述，仍须在插件 A 卸载前用完借用视图。
  auto empty = caors::meta::registry_builder{}.build();
  if (!empty)
    return fail("空注册代构建失败");
  const auto fallback = empty->resolve(source);
  if (!empty->owns(fallback) || fallback.id() != source.id() || fallback.stable_id() ||
      fallback.capability<marker_contract>() || empty->resolve(source.id()))
    return fail("原生回退泄漏源代登记信息或隐式插入类型");

  auto left = a->resolve<shared_plugin_type>().capability<marker_contract>();
  auto right = b->resolve<shared_plugin_type>().capability<marker_contract>();
  if (!left || !right || left.read() != 7 || right.read() != 42 ||
      caors::meta::resolve<shared_plugin_type>().capability<marker_contract>())
    return fail("共享库显式绑定未按注册代隔离");

  using name_fn = void (*)(caors::string_name*);
  const auto name_a = reloaded_plugin_a.find_function<name_fn>("caors_test_plugin_a_name");
  const auto name_b = plugin_b.find_function<name_fn>("caors_test_plugin_b_name");
  const caors::string_name host_name{"caors.identity.shared.name"};
  if (!name_a || !name_b) {
    return fail("无法查找插件字符串身份函数");
  }
  caors::string_name plugin_a_name;
  caors::string_name plugin_b_name;
  name_a(&plugin_a_name);
  name_b(&plugin_b_name);
  if (plugin_a_name != host_name || plugin_b_name != host_name) {
    return fail("跨模块字符串驻留身份不一致");
  }
  const auto create = reloaded_plugin_a.find_function<void* (*)()>("caors_test_plugin_a_create");
  const auto destroy =
      reloaded_plugin_a.find_function<int (*)(void*) noexcept>("caors_test_plugin_a_destroy");
  if (!create || !destroy || destroy(create()) != 42) {
    return fail("跨模块创建与创建方释放协议失败");
  }

  return 0;
}
