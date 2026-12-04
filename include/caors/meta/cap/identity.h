// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/export.h"
#include "caors/meta/detail/canonical_type_name.h"

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <type_traits>

namespace caors::meta::cap {
/** @brief capability concept 的进程内查询 ID。 */
class capability_id {
public:
  constexpr capability_id() noexcept = default;
  explicit constexpr capability_id(std::uint64_t value) noexcept : value_(value) {}

  [[nodiscard]] static constexpr capability_id invalid() noexcept { return capability_id{}; }
  [[nodiscard]] constexpr std::uint64_t value() const noexcept { return value_; }
  [[nodiscard]] explicit constexpr operator bool() const noexcept { return value_ != 0; }

  friend constexpr bool operator==(capability_id lhs, capability_id rhs) noexcept {
    return lhs.value_ == rhs.value_;
  }

  friend constexpr bool operator!=(capability_id lhs, capability_id rhs) noexcept {
    return !(lhs == rhs);
  }

private:
  std::uint64_t value_ = 0;
};

using capability_key = capability_id;

namespace detail {
[[nodiscard]] CAORS_API capability_id get_or_create_capability_id(const char* canonical_name,
                                                                  std::size_t length) noexcept;
}

/** @brief 返回能力类型在当前进程内的唯一 key。 */
template <typename Capability> [[nodiscard]] capability_key capability_key_of() noexcept {
  using capability_type = std::remove_cvref_t<Capability>;
  constexpr std::string_view canonical_name =
      meta::detail::canonical_cpp_type_name<capability_type>();
  static const capability_key key =
      detail::get_or_create_capability_id(canonical_name.data(), canonical_name.size());
  return key;
}

} // namespace caors::meta::cap
