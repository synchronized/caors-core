// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/identity/compiler_type_name.h"
#include "caors/identity/guid.h"
#include "caors/identity/stable_type_id.h"
#include "caors/identity/string_name.h"
#include "caors/identity/type_id.h"
#include "caors/identity/type_declaration.h"
#include "caors/memory/memory_tag.h"

#ifdef GLM_FORCE_DEPTH_ZERO_TO_ONE
#error "基础组件向调用方传播了 GLM 设置"
#endif

struct actor {};

template <> struct caors::type_declaration_traits<actor> {
  static constexpr caors::type_declaration value{
      .stable_id = caors::stable_type_id::literal("2148d12b-9da2-4582-967a-5703297b465c"),
      .name = "game.actor"};
};

int main() {
  constexpr auto name = caors::declared_type_name<const actor&>();
  static_assert(name == "game.actor");
  static_assert(caors::declared_type_name<caors::string>() == "caors.string");
  static_assert(caors::declared_stable_type_id<caors::string>() !=
                caors::declared_stable_type_id<std::string>());
  static_assert(caors::declared_stable_type_id<std::chrono::seconds>() ==
                caors::stable_type_id::literal("71400b94-a3a7-490f-87b8-a276686b107a"));
  struct unnamed {};
  static_assert(caors::declared_type_name<unnamed>().empty());
  constexpr auto stable = caors::declared_stable_type_id<const actor&>();
  static_assert(stable == caors::stable_type_id::literal("2148d12b-9da2-4582-967a-5703297b465c"));
  if (std::hash<caors::stable_type_id>{}(stable) != caors::guid_hash{}(stable.value()))
    return 7;
  if (caors::set_memory_tag_limits({0, 0}))
    return 2;
  const auto string_tag = caors::register_memory_tag("caors.string_name");
  const auto type_tag = caors::register_memory_tag("caors.type_identity");
  if (string_tag == type_tag || string_tag == caors::memory_tag{} ||
      type_tag == caors::memory_tag{})
    return 3;
  const auto strings_before = caors::statistics(string_tag).allocation_count;
  const auto types_before = caors::statistics(type_tag).allocation_count;
  caors::error status;
  const auto interned = caors::string_name::try_intern(name, status);
  if (status.failed())
    return 1;
  if (caors::statistics(string_tag).allocation_count <= strings_before ||
      caors::statistics(type_tag).allocation_count != types_before)
    return 4;
  if (caors::string_name::find(name) != interned || interned.view() != name)
    return 1;
  static_assert(!caors::compiler_type_name<int>().empty());
  // 不导入命名空间，验证安装头的 ADL 和标准哈希特化。
  if (!(interned == name) || name != interned ||
      std::hash<caors::string_name>{}(interned) != caors::string_name::hash{}(interned))
    return 6;
  const caors::type_id id = caors::type_id_of<int>();
  if (!id || caors::type_id_of<const int&>() != id || caors::type_id_of<void>())
    return 1;
  const auto key = caors::declare_shared_type<actor>();
  if (!key || caors::bind_shared_type(key) != caors::type_binding::duplicate ||
      !caors::type_id_of<actor>() || caors::type_id_of<actor>() == id)
    return 1;
  const auto usage = caors::memory_tag_table_statistics();
  if (caors::statistics(type_tag).allocation_count <= types_before || usage.entries != 0 ||
      usage.longest_name_bytes != 0)
    return 5;
  constexpr auto dns = caors::guid::literal("6ba7b810-9dad-11d1-80b4-00c04fd430c8");
  constexpr auto expected = caors::guid::literal("2ed6657d-e927-568b-95e1-2665a8aea6a2");
  return caors::guid::v5(dns, "www.example.com") == expected ? 0 : 1;
}
