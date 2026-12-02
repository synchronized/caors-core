// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/type_id.h"
#include "caors/meta/cap/binding.h"
#include "caors/meta/cap/model.h"
#include "caors/meta/cap/type_capability_base.h"
#include "caors/meta/cap/type_capability_view_base.h"
#include "caors/meta/detail/call_guard.h"
#include "caors/meta/detail/constructor_access.h"
#include "caors/serialization/data_schema.h"
#include "caors/serialization/error.h"
#include "caors/serialization/logical_io.h"

namespace caors::serialization::cap {

/** @brief 格式无关的 Codec 擦除操作。写出、构造和就地恢复可独立提供。 */
struct codec_ops {
  error (*write)(logical::writer&, const void*){};
  result<meta::any> (*construct)(meta::type, logical::reader_node, memory_resource*){};
  error (*restore_into)(logical::reader_node, void*){};
};

/** @brief 绑定的原生类型与逻辑空值约定。 */
struct codec_data {
  type_id owner{};
  bool nullable = true;
  /** @brief 可选的独立逻辑契约。省略时只验证通用结构和空值约束。 */
  std::optional<data_schema> schema{};
};

namespace detail {
template <typename T> struct standard_codec;
}

class codec_facade;
template <meta::cap::access A> class codec_view;
/** @brief 由 Serialization 定义、通过 Meta Registry 安装的逻辑读写协议。 */
struct codec {
  using ops_type = codec_ops;
  using data_type = codec_data;
  using facade_type = codec_facade;
  template <meta::cap::access A> using view_type = codec_view<A>;
  static bool validate(const meta::cap::capability_binding<codec>& b) noexcept {
    return b.data.owner && (b.ops.write || b.ops.construct || b.ops.restore_into);
  }
  /** @brief 为 T 装配 Codec 的静态回调，可直接传给类型构建器的 capability()。 */
  template <typename T, typename Codec = detail::standard_codec<T>>
  [[nodiscard]] static meta::cap::capability_binding<codec> of();
};

/** @brief 借用实例执行逻辑 Codec。宿主须活过调用，恢复只对可写借用开放。 */
template <meta::cap::access A>
class codec_view final : public meta::cap::type_capability_view_base<codec, A> {
  using base = meta::cap::type_capability_view_base<codec, A>;
  friend class meta::cap::type_capability_base<codec>;
  using base::base;

public:
  codec_view() = default;
  [[nodiscard]] error write(logical::writer& out) const {
    meta::detail::layer_call_guard guard{this->get_type()};
    if (!guard || !this->valid() || !this->binding_->ops.write)
      return errc::unsupported;
    return this->binding_->ops.write(out, this->data());
  }
  [[nodiscard]] error restore_into(logical::reader_node input) const
    requires(A == meta::cap::access::read_write)
  {
    meta::detail::layer_call_guard guard{this->get_type()};
    if (!guard || !this->valid() || !this->binding_->ops.restore_into)
      return errc::unsupported;
    return this->binding_->ops.restore_into(input, this->host_.mutable_data());
  }
};

/** @brief 借用注册代中的绑定，查询本类型提供的 Codec 操作。 */
class codec_facade final : public meta::cap::type_capability_base<codec> {
  friend class meta::type;
  codec_facade(meta::type owner, const meta::cap::capability_binding<codec>* b) noexcept
      : type_capability_base(owner, b && b->data.owner == owner.id() ? b : nullptr) {}

public:
  codec_facade() = default;
  [[nodiscard]] bool can_write() const noexcept { return valid() && binding_->ops.write; }
  [[nodiscard]] bool can_construct() const noexcept { return valid() && binding_->ops.construct; }
  [[nodiscard]] bool can_restore_into() const noexcept {
    return valid() && binding_->ops.restore_into;
  }
  /** @brief 在指定资源上直接构造宿主值，错误时返回 Codec 的原因。 */
  [[nodiscard]] result<meta::any> construct(logical::reader_node input,
                                            memory_resource* resource = nullptr) const {
    meta::detail::layer_call_guard guard{owner_};
    if (!guard || !can_construct())
      return unexpected{error{errc::unsupported}};
    return binding_->ops.construct(owner_, input, resource);
  }
  [[nodiscard]] bool nullable() const noexcept { return valid() && binding_->data.nullable; }
  /** @brief 返回借用的逻辑契约。未配置时返回空指针。 */
  [[nodiscard]] const data_schema* schema() const noexcept {
    return valid() && binding_->data.schema ? &*binding_->data.schema : nullptr;
  }
};

namespace detail {
template <typename T, typename C> struct typed_codec {
  using value_type = T;
  using implementation_type = C;
};
}
} // namespace caors::serialization::cap

namespace caors::meta::cap {
/** @brief 将强类型逻辑读写回调装配为同一份 Codec 绑定。 */
template <typename Traits> struct capability_model<serialization::cap::codec, Traits> {
  static capability_binding<serialization::cap::codec> make() {
    using T = typename Traits::value_type;
    using Codec = typename Traits::implementation_type;
    namespace logical = serialization::logical;
    static_assert(std::same_as<T, std::remove_cvref_t<T>> && std::is_object_v<T>);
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
    capability_binding<serialization::cap::codec> codec;
    codec.data.owner = runtime_type_of<T>();
    if constexpr (requires { Codec::nullable; })
      codec.data.nullable = Codec::nullable;
    if constexpr (requires {
                    { Codec::schema() } -> std::same_as<serialization::data_schema>;
                  })
      codec.data.schema = Codec::schema();
    if constexpr (writes) {
      codec.ops.write = [](logical::writer& out, const void* source) {
        return Codec::write(out, *static_cast<const T*>(source));
      };
    }
    if constexpr (constructs) {
      codec.ops.construct = [](meta::type type, logical::reader_node in,
                               memory_resource* resource) {
        return meta::detail::constructor_access::convert<T>(std::move(type), resource,
                                                            [&] { return Codec::construct(in); });
      };
    }
    if constexpr (restores) {
      codec.ops.restore_into = [](logical::reader_node in, void* target) {
        return Codec::restore_into(in, *static_cast<T*>(target));
      };
    }
    return codec;
  }
};
} // namespace caors::meta::cap

namespace caors::serialization::cap {
template <typename T, typename Codec> meta::cap::capability_binding<codec> codec::of() {
  return meta::cap::capability_model<codec, detail::typed_codec<T, Codec>>::make();
}
} // namespace caors::serialization::cap
