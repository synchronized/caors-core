// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/type_id.h"
#include "caors/meta/detail/constructor_access.h"
#include "caors/serialization/logical_io.h"

namespace caors::serialization {
namespace detail {

struct plan_codec {
  type_id owner;
  bool nullable;
  error (*write)(logical::writer&, const void*){};
  result<meta::any> (*construct)(meta::type, logical::reader_node, memory_resource*){};
  error (*restore_into)(logical::reader_node, void*){};
};

} // namespace detail

/** @brief 生成供类型 metadata 登记的显式 Codec。Codec 可独立提供静态
 * write、construct、restore_into。 write(writer&, const T&) 与 restore_into(reader_node, T&) 返回
 * error；construct(reader_node) 返回 T 或 result<T>。直接返回 T 支持不可移动类型。若声明
 * nullable=false，Plan 禁止读写 null。 各入口可并发调用，不得保留借用。错误原样返回，原生异常传播。
 */
template <typename T, typename Codec>
  requires(std::same_as<T, std::remove_cvref_t<T>> && std::is_object_v<T>)
[[nodiscard]] detail::plan_codec codec_of() {
  constexpr bool writes = requires(logical::writer& out, const T& source) {
    { Codec::write(out, source) } -> std::same_as<error>;
  };
  constexpr bool constructs = requires(logical::reader_node in) {
    requires std::same_as<decltype(Codec::construct(in)), T> ||
                 std::same_as<decltype(Codec::construct(in)), result<T>>;
  };
  constexpr bool restores = requires(logical::reader_node in, T& target) {
    { Codec::restore_into(in, target) } -> std::same_as<error>;
  };
  static_assert(writes || constructs || restores);
  detail::plan_codec codec{runtime_type_of<T>(), true};
  if constexpr (requires { Codec::nullable; })
    codec.nullable = Codec::nullable;
  if constexpr (writes) {
    codec.write = [](logical::writer& out, const void* source) {
      return Codec::write(out, *static_cast<const T*>(source));
    };
  }
  if constexpr (constructs) {
    codec.construct = [](meta::type type, logical::reader_node in, memory_resource* resource) {
      return meta::detail::constructor_access::convert<T>(std::move(type), resource,
                                                          [&] { return Codec::construct(in); });
    };
  }
  if constexpr (restores) {
    codec.restore_into = [](logical::reader_node in, void* target) {
      return Codec::restore_into(in, *static_cast<T*>(target));
    };
  }
  return codec;
}

} // namespace caors::serialization
