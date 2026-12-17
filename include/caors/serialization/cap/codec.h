// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/containers/string.h"
#include "caors/containers/vector.h"
#include "caors/identity/type_id.h"
#include "caors/meta/cap/binding.h"
#include "caors/meta/cap/detail/related_type.h"
#include "caors/meta/cap/facade_base.h"
#include "caors/meta/cap/model.h"
#include "caors/meta/cap/view_base.h"
#include "caors/meta/value/detail/any_construction.h"
#include "caors/serialization/data_schema.h"
#include "caors/serialization/error.h"
#include "caors/serialization/metadata.h"
#include "caors/serialization/reader.h"
#include "caors/serialization/writer.h"

#include <array>
#include <cstdint>
#include <limits>
#include <memory>
#include <type_traits>

namespace caors::serialization {

/** @brief 借用本次 Codec 写入的记录及执行预算，仅可写入预声明类型的字段。 */
class codec_write_context {
public:
  codec_write_context(const codec_write_context&) = delete;
  codec_write_context& operator=(const codec_write_context&) = delete;
  /** @brief 向当前记录写入字段名及子值，失败时保留首个字段诊断。 */
  template <typename T> [[nodiscard]] error write_field(std::string_view name, const T& value) {
    return write(name, type_id_of<T>(), std::addressof(value));
  }
  /** @brief 按借用对象的实际类型写字段。该类型须属于同代、具有稳定 GUID 且已声明为子类型。 */
  [[nodiscard]] virtual error write_dynamic_field(std::string_view, meta::const_any_ref) {
    return errc::unsupported;
  }

protected:
  codec_write_context() = default;
  ~codec_write_context() = default;

private:
  virtual error write(std::string_view, type_id, const void*) = 0;
};

/** @brief 在当前输入记录中按冻结的子计划构造字段，结果使用本次执行指定的资源。 */
class codec_read_context {
public:
  codec_read_context(const codec_read_context&) = delete;
  codec_read_context& operator=(const codec_read_context&) = delete;
  /** @brief 从当前输入记录构造具名字段。字段缺失时返回 not_found。 */
  template <typename T> [[nodiscard]] result<meta::any> construct_field(std::string_view name) {
    return construct(name, type_id_of<T>());
  }
  /** @brief 按 Codec 提供的稳定类型 GUID，在预声明子类型中选择字段构造计划。 */
  [[nodiscard]] virtual result<meta::any> construct_dynamic_field(std::string_view, caors::guid) {
    return unexpected{error{errc::unsupported}};
  }

protected:
  codec_read_context() = default;
  ~codec_read_context() = default;

private:
  virtual result<meta::any> construct(std::string_view, type_id) = 0;
};
} // namespace caors::serialization

namespace caors::serialization::cap {

/** @brief 格式无关的 Codec 擦除操作。写出、构造和就地恢复可独立提供。 */
struct codec_ops {
  error (*write)(writer&, const void*){};
  result<meta::any> (*construct)(meta::type, reader_node, caors::memory_resource*){};
  error (*restore_into)(reader_node, void*){};
  error (*write_fields)(writer&, const void*, codec_write_context&){};
  result<meta::any> (*construct_fields)(meta::type, reader_node, caors::memory_resource*,
                                        codec_read_context&){};
  error (*restore_fields)(reader_node, void*, codec_read_context&){};
};

/** @brief Codec 记录中可能包含引用的逻辑字段及其子计划类型。 */
struct codec_reference_field {
  caors::string name;
  type_id child;
};

/** @brief 绑定的原生类型与逻辑空值约定。 */
struct codec_data {
  type_id owner{};
  bool nullable = true;
  /** @brief 可选的独立逻辑契约。省略时只验证通用结构和空值约束。 */
  std::optional<data_schema> schema{};
  using related_type = meta::type (*)(const meta::type&) noexcept;
  caors::vector<related_type> dependencies{};
  /** @brief 未声明时扫描返回 unsupported，空集合显式声明无引用。 */
  std::optional<caors::vector<codec_reference_field>> references{};
};

namespace detail {
template <typename T> struct standard_codec;
template <typename R, typename T>
concept constructed_value = std::same_as<R, T> || std::same_as<R, result<T>>;
}

class codec_facade;
template <meta::cap::access A> class codec_view;
/** @brief 由 Serialization 定义、通过 Meta Registry 安装的逻辑读写协议。 */
struct codec {
  using reference_fields = caors::vector<codec_reference_field>;
  /** @brief 按存档字段名委托扫描，Child 须列在 of 的子类型中。 */
  template <typename Child> static codec_reference_field field(std::string_view name) {
    return {caors::string{name}, type_id_of<Child>()};
  }
  using ops_type = codec_ops;
  using data_type = codec_data;
  using facade_type = codec_facade;
  template <meta::cap::access A> using view_type = codec_view<A>;
  static bool validate(const meta::cap::binding<codec>& b) noexcept {
    return b.data.owner && (b.ops.write || b.ops.construct || b.ops.restore_into ||
                            b.ops.write_fields || b.ops.construct_fields || b.ops.restore_fields);
  }
  /** @brief 为 T 装配逻辑回调。Children 指定可委托给子计划的原生字段类型。
   * 冻结计划优先使用接收上下文的重载。构造结果使用的资源须活过结果对象。 */
  template <typename T, typename Codec = detail::standard_codec<T>, typename... Children>
  [[nodiscard]] static meta::cap::binding<codec> of();

  /** @brief 将强类型包装的指定成员作为整个逻辑值，支持 GUID 和不超过 64 位的非布尔整数。
   * 构造时先默认初始化宿主，再写入该成员。原位恢复仅修改此成员，类型不符或越界时保留原值。
   * 仅适用于没有其他持久状态、无需额外校验的包装类型。 */
  template <auto Member> [[nodiscard]] static meta::cap::binding<codec> member();
};

/** @brief 借用实例执行逻辑 Codec。宿主须活过调用，恢复只对可写借用开放。 */
template <meta::cap::access A> class codec_view final : public meta::cap::view_base<codec, A> {
  using base = meta::cap::view_base<codec, A>;
  friend class meta::cap::facade_base<codec>;
  using base::base;

public:
  codec_view() = default;
  [[nodiscard]] error write(writer& out, codec_write_context* context = nullptr) const {
    if (!this->valid())
      return errc::unsupported;
    if (context && this->binding_->ops.write_fields)
      return this->binding_->ops.write_fields(out, this->data(), *context);
    if (!this->binding_->ops.write)
      return errc::unsupported;
    return this->binding_->ops.write(out, this->data());
  }
  [[nodiscard]] error restore_into(reader_node input, codec_read_context* context = nullptr) const
    requires(A == meta::cap::access::read_write)
  {
    if (!this->valid())
      return errc::unsupported;
    if (context && this->binding_->ops.restore_fields)
      return this->binding_->ops.restore_fields(input, this->host_.data(), *context);
    if (!this->binding_->ops.restore_into)
      return errc::unsupported;
    return this->binding_->ops.restore_into(input, this->host_.data());
  }
};

/** @brief 借用注册代中的绑定，查询本类型提供的 Codec 操作。 */
class codec_facade final : public meta::cap::facade_base<codec> {
  friend class meta::type;
  codec_facade(meta::type owner, const meta::cap::binding<codec>* b) noexcept
      : facade_base(owner, b && b->data.owner == owner.id() ? b : nullptr) {}

public:
  codec_facade() = default;
  [[nodiscard]] bool can_write() const noexcept {
    return valid() && (binding_->ops.write || binding_->ops.write_fields);
  }
  [[nodiscard]] bool can_construct() const noexcept {
    return valid() && (binding_->ops.construct || binding_->ops.construct_fields);
  }
  [[nodiscard]] bool can_restore_into() const noexcept {
    return valid() && (binding_->ops.restore_into || binding_->ops.restore_fields);
  }
  /** @brief 在指定资源上直接构造宿主值，错误时返回 Codec 的原因。 */
  [[nodiscard]] result<meta::any> construct(reader_node input,
                                            caors::memory_resource* resource = nullptr,
                                            codec_read_context* context = nullptr) const {
    if (!valid())
      return unexpected{error{errc::unsupported}};
    if (context && binding_->ops.construct_fields)
      return binding_->ops.construct_fields(owner_, input, resource, *context);
    if (!binding_->ops.construct)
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
template <typename T, typename M, M T::* Member> struct member_codec {
  static_assert(Member != nullptr && !std::is_const_v<M> && !std::is_volatile_v<M>);
  static_assert(std::is_default_constructible_v<T>);
  static_assert(std::is_same_v<M, caors::guid> ||
                (std::is_integral_v<M> && !std::is_same_v<M, bool> && sizeof(M) <= 8));

  static constexpr bool nullable = false;
  static data_schema schema() {
    constexpr auto kind = std::is_same_v<M, caors::guid> ? value_kind::guid
                          : std::is_signed_v<M>          ? value_kind::int64
                                                         : value_kind::uint64;
    return data_schema::build(std::array<schema_node, 1>{kind}).value();
  }

  static error write(writer& out, const T& source) {
    if constexpr (std::is_same_v<M, caors::guid>)
      return out.write_guid(source.*Member);
    else if constexpr (std::is_signed_v<M>)
      return out.write_i64(source.*Member);
    else
      return out.write_u64(source.*Member);
  }

  static error restore_into(reader_node in, T& target) {
    using scalar =
        std::conditional_t<std::is_same_v<M, caors::guid>, caors::guid,
                           std::conditional_t<std::is_signed_v<M>, std::int64_t, std::uint64_t>>;
    const auto* value = in.get_if<scalar>();
    if (!value)
      return errc::invalid_argument;
    if constexpr (std::is_integral_v<M>) {
      if (*value < (std::numeric_limits<M>::min)() || *value > (std::numeric_limits<M>::max)())
        return errc::invalid_argument;
    }
    target.*Member = static_cast<M>(*value);
    return {};
  }

  static result<T> construct(reader_node in) {
    T target{};
    if (auto e = restore_into(in, target); e.failed())
      return unexpected{e};
    return target;
  }
};

template <typename T, typename C> struct typed_codec {
  using value_type = T;
  using implementation_type = C;
};
}
} // namespace caors::serialization::cap

namespace caors::meta::cap {
/** @brief 将强类型逻辑读写回调装配为同一份 Codec 绑定。 */
template <typename Traits> struct model<serialization::cap::codec, Traits> {
  static binding<serialization::cap::codec> make() {
    using T = typename Traits::value_type;
    using Codec = typename Traits::implementation_type;
    static_assert(std::same_as<T, std::remove_cvref_t<T>> && std::is_object_v<T>);
    constexpr bool writes = requires(serialization::writer& out, const T& source) {
      { Codec::write(out, source) } -> std::same_as<error>;
    };
    constexpr bool uses_resource =
        requires(serialization::reader_node in, caors::memory_resource* resource) {
          { Codec::construct(in, resource) } -> serialization::cap::detail::constructed_value<T>;
        };
    constexpr bool constructs = uses_resource || requires(serialization::reader_node in) {
      { Codec::construct(in) } -> serialization::cap::detail::constructed_value<T>;
    };
    constexpr bool restores = requires(serialization::reader_node in, T& target) {
      { Codec::restore_into(in, target) } -> std::same_as<error>;
    };
    using read_context = serialization::codec_read_context;
    using write_context = serialization::codec_write_context;
    constexpr bool writes_fields =
        requires(serialization::writer& out, const T& v, write_context& ctx) {
          { Codec::write(out, v, ctx) } -> std::same_as<error>;
        };
    constexpr bool constructs_fields = requires(serialization::reader_node in, read_context& ctx,
                                                caors::memory_resource* resource) {
      { Codec::construct(in, resource, ctx) } -> serialization::cap::detail::constructed_value<T>;
    };
    constexpr bool restores_fields =
        requires(serialization::reader_node in, T& v, read_context& ctx) {
          { Codec::restore_into(in, v, ctx) } -> std::same_as<error>;
        };
    static_assert(writes || constructs || restores || writes_fields || constructs_fields ||
                  restores_fields);
    binding<serialization::cap::codec> codec;
    codec.data.owner = type_id_of<T>();
    if constexpr (requires { Codec::nullable; })
      codec.data.nullable = Codec::nullable;
    if constexpr (requires { Codec::references(); })
      codec.data.references = Codec::references();
    if constexpr (requires {
                    { Codec::schema() } -> std::same_as<serialization::data_schema>;
                  })
      codec.data.schema = Codec::schema();
    if constexpr (writes) {
      codec.ops.write = [](serialization::writer& out, const void* source) {
        return Codec::write(out, *static_cast<const T*>(source));
      };
    }
    if constexpr (constructs) {
      codec.ops.construct = [](meta::type type, serialization::reader_node in,
                               caors::memory_resource* resource) {
        return meta::detail::any_construction::convert<T>(std::move(type), resource, [&] {
          if constexpr (uses_resource)
            return Codec::construct(in, resource);
          else
            return Codec::construct(in);
        });
      };
    }
    if constexpr (restores) {
      codec.ops.restore_into = [](serialization::reader_node in, void* target) {
        return Codec::restore_into(in, *static_cast<T*>(target));
      };
    }
    if constexpr (writes_fields)
      codec.ops.write_fields = [](serialization::writer& out, const void* v, write_context& ctx) {
        return Codec::write(out, *static_cast<const T*>(v), ctx);
      };
    if constexpr (constructs_fields)
      codec.ops.construct_fields = [](meta::type type, serialization::reader_node in,
                                      caors::memory_resource* resource, read_context& ctx) {
        return meta::detail::any_construction::convert<T>(
            std::move(type), resource, [&] { return Codec::construct(in, resource, ctx); });
      };
    if constexpr (restores_fields)
      codec.ops.restore_fields = [](serialization::reader_node in, void* v, read_context& ctx) {
        return Codec::restore_into(in, *static_cast<T*>(v), ctx);
      };
    return codec;
  }
};
} // namespace caors::meta::cap

namespace caors::serialization::cap {
template <auto Member> meta::cap::binding<codec> codec::member() {
  return []<typename T, typename M>(M T::*) {
    return codec::of<T, detail::member_codec<T, M, Member>>();
  }(Member);
}

template <typename T, typename Codec, typename... Children> meta::cap::binding<codec> codec::of() {
  auto binding = meta::cap::model<codec, detail::typed_codec<T, Codec>>::make();
  binding.data.dependencies = {&meta::cap::detail::related_type<Children>...};
  return binding;
}
} // namespace caors::serialization::cap
