// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/export.h"
#include "caors/meta/detail/canonical_type_name.h"
#include "caors/meta/identity_id.h"

#include <cstddef>
#include <string_view>
#include <type_traits>

namespace caors::meta {
namespace detail {
[[nodiscard]] CAORS_API capability_id get_or_create_capability_id(const char* canonical_name,
                                                                  std::size_t length) noexcept;
}

/** @brief 已登记的静态能力键和借用的数据指针。 */
struct capability_entry {
  capability_key key{};
  const void* data = nullptr;

  [[nodiscard]] bool valid() const noexcept { return key && data != nullptr; }
};

/** @brief 返回能力类型在当前进程内的唯一 key。 */
template <typename Capability> [[nodiscard]] capability_key capability_key_of() noexcept {
  using capability_type = std::remove_cvref_t<Capability>;
  constexpr std::string_view canonical_name = detail::canonical_cpp_type_name<capability_type>();
  static const capability_key key =
      detail::get_or_create_capability_id(canonical_name.data(), canonical_name.size());
  return key;
}

} // namespace caors::meta
