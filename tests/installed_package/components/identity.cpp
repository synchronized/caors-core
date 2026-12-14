// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/identity/compiler_type_name.h"
#include "caors/identity/guid.h"
#include "caors/identity/string_name.h"
#include "caors/identity/type_guid.h"
#include "caors/identity/type_id.h"
#include "caors/identity/type_name.h"
#include "caors/memory/memory_tag.h"

#ifdef GLM_FORCE_DEPTH_ZERO_TO_ONE
#error "基础组件向调用方传播了 GLM 设置"
#endif

struct actor {};

template <> struct caors::identity::type_name_traits<actor> {
  static constexpr std::string_view value = "game.actor";
};

template <> struct caors::identity::type_guid_traits<actor> {
  static constexpr auto value = caors::guid::literal("2148d12b-9da2-4582-967a-5703297b465c");
};

int main() {
  constexpr auto name = caors::identity::declared_type_name<const actor&>();
  static_assert(name == "game.actor");
  static_assert(caors::identity::declared_type_name<caors::string>() == "caors.string");
  struct unnamed {};
  static_assert(caors::identity::declared_type_name<unnamed>().empty());
  static_assert(caors::identity::declared_type_guid<const actor&>() ==
                caors::identity::type_guid_traits<actor>::value);
  using namespace caors::memory;
  if (set_memory_tag_limits({0, 0}))
    return 2;
  const auto string_tag = register_memory_tag("caors.string_name");
  const auto type_tag = register_memory_tag("caors.type_identity");
  if (string_tag == type_tag || string_tag == memory_tag{} || type_tag == memory_tag{})
    return 3;
  const auto strings_before = statistics(string_tag).allocation_count;
  const auto types_before = statistics(type_tag).allocation_count;
  caors::error status;
  const auto interned = caors::string_name::try_intern(name, status);
  if (status.failed())
    return 1;
  if (statistics(string_tag).allocation_count <= strings_before ||
      statistics(type_tag).allocation_count != types_before)
    return 4;
  if (caors::identity::string_name::find(name) != interned || interned.view() != name)
    return 1;
  using caors::guid;
  static_assert(!caors::identity::compiler_type_name<int>().empty());
  const caors::identity::type_id id = caors::identity::type_id_of<int>();
  if (!id || caors::type_id_of<const int&>() != id || caors::type_id_of<void>())
    return 1;
  const auto key = caors::identity::declare_shared_type<actor>();
  if (!key || caors::identity::bind_shared_type(key) != caors::identity::type_binding::duplicate ||
      !caors::type_id_of<actor>() || caors::type_id_of<actor>() == id)
    return 1;
  const auto usage = memory_tag_table_statistics();
  if (statistics(type_tag).allocation_count <= types_before || usage.entries != 0 ||
      usage.longest_name_bytes != 0)
    return 5;
  constexpr auto dns = guid::literal("6ba7b810-9dad-11d1-80b4-00c04fd430c8");
  constexpr auto expected = guid::literal("2ed6657d-e927-568b-95e1-2665a8aea6a2");
  return guid::v5(dns, "www.example.com") == expected ? 0 : 1;
}
