// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_SERIALIZATION_CODEC_H_
#define CAORS_SERIALIZATION_CODEC_H_

#include "caors/base/clock.h"
#include "caors/meta/capability_traits.h"
#include "caors/meta/query.h"
#include "caors/meta/type.h"
#include "caors/meta/value/any_ref.h"
#include "caors/serialization/cap/codec/std.h"
#include "caors/serialization/codec_ops.h"
#include "caors/serialization/error.h"
#include "caors/serialization/reader.h"
#include "caors/serialization/writer.h"

#include <array>
#include <chrono>
#include <filesystem>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>

namespace caors::serialization {

struct context;

class codec_capability;
class codec_view;

/** @brief 可特化的类型序列化 codec。 */
template <typename T> struct codec_traits {
  static constexpr bool can_write = false;
  static constexpr bool can_read = false;
  static constexpr bool can_make_value = false;
  static constexpr decode_requirement requirement = decode_requirement::none;
};

namespace detail {

[[nodiscard]] inline error read_caors_string(reader& reader, string& value) {
  return reader.read_string(value);
}

[[nodiscard]] inline error read_std_string(reader& reader, std::string& value) {
  string text;
  const error status = reader.read_string(text);
  if (status) {
    return status;
  }

  value.assign(text.data(), text.size());
  return {};
}

[[nodiscard]] inline error read_guid(reader& reader, guid& value) {
  string text;
  const error status = reader.read_string(text);
  if (status) {
    return status;
  }

  const std::optional<guid> parsed = guid::parse(std::string_view{text.data(), text.size()});
  if (!parsed.has_value()) {
    return {errc::invalid_argument};
  }

  value = *parsed;
  return {};
}

[[nodiscard]] inline error read_type_guid(reader& reader, type_guid& value) {
  guid parsed;
  const error status = read_guid(reader, parsed);
  if (status) {
    return status;
  }

  value = type_guid{parsed};
  return {};
}

[[nodiscard]] inline error read_filesystem_path(reader& reader, std::filesystem::path& value) {
  string text;
  const error status = reader.read_string(text);
  if (status) {
    return status;
  }

  value = std::filesystem::path{std::string_view{text.data(), text.size()}};
  return {};
}

[[nodiscard]] inline error read_i64_or_u64(reader& reader, std::int64_t& value) {
  error status = reader.read_i64(value);
  if (!status) {
    return {};
  }

  std::uint64_t unsigned_value = 0;
  status = reader.read_u64(unsigned_value);
  if (status) {
    return status;
  }

  if (unsigned_value > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
    return {errc::invalid_argument};
  }

  value = static_cast<std::int64_t>(unsigned_value);
  return {};
}

template <typename T> [[nodiscard]] inline error read_chrono(reader& reader, T& target) {
  std::int64_t count = 0;
  if (auto status = read_i64_or_u64(reader, count))
    return status;
  auto decoded = cap::detail::chrono_count<T>::decode(count);
  if (!decoded)
    return decoded.error();
  target = *decoded;
  return {};
}

} // namespace detail

/** @brief `caors::string` 的字符串 codec。 */
template <> struct codec_traits<string> {
  static constexpr bool can_write = true;
  static constexpr bool can_read = true;
  static constexpr bool can_make_value = true;

  [[nodiscard]] static error write(writer& writer, const string& value) {
    return writer.write_string(value);
  }

  [[nodiscard]] static error read(reader& reader, string& value) {
    return detail::read_caors_string(reader, value);
  }

  [[nodiscard]] static variant_result make_value(const string& value) {
    return variant::from(value);
  }
};

/** @brief `std::string` 的字符串 codec。 */
template <> struct codec_traits<std::string> {
  static constexpr bool can_write = true;
  static constexpr bool can_read = true;
  static constexpr bool can_make_value = true;

  [[nodiscard]] static error write(writer& writer, const std::string& value) {
    return writer.write_string(value);
  }

  [[nodiscard]] static error read(reader& reader, std::string& value) {
    return detail::read_std_string(reader, value);
  }

  [[nodiscard]] static variant_result make_value(const std::string& value) {
    return variant::from(value);
  }
};

/** @brief `std::string_view` 的只写借用字符串 codec。 */
template <> struct codec_traits<std::string_view> {
  static constexpr bool can_write = true;
  static constexpr bool can_read = false;
  static constexpr bool can_make_value = true;

  [[nodiscard]] static error write(writer& writer, std::string_view value) {
    return writer.write_string(value);
  }

  [[nodiscard]] static variant_result make_value(std::string_view value) {
    return variant::from(value);
  }
};

/** @brief `guid` 的字符串 codec。 */
template <> struct codec_traits<guid> {
  static constexpr bool can_write = true;
  static constexpr bool can_read = true;
  static constexpr bool can_make_value = true;

  [[nodiscard]] static error write(writer& writer, guid value) {
    std::array<char, guid::text_size> buffer;
    return writer.write_string(value.format_to(buffer));
  }

  [[nodiscard]] static error read(reader& reader, guid& value) {
    return detail::read_guid(reader, value);
  }

  [[nodiscard]] static variant_result make_value(guid value) {
    std::array<char, guid::text_size> buffer;
    return variant::from(value.format_to(buffer));
  }
};

/** @brief `type_guid` 的字符串 codec。 */
template <> struct codec_traits<type_guid> {
  static constexpr bool can_write = true;
  static constexpr bool can_read = true;
  static constexpr bool can_make_value = true;

  [[nodiscard]] static error write(writer& writer, type_guid value) {
    return codec_traits<guid>::write(writer, value.value);
  }

  [[nodiscard]] static error read(reader& reader, type_guid& value) {
    return detail::read_type_guid(reader, value);
  }

  [[nodiscard]] static variant_result make_value(type_guid value) {
    return codec_traits<guid>::make_value(value.value);
  }
};

/** @brief `std::filesystem::path` 的通用路径字符串 codec。 */
template <> struct codec_traits<std::filesystem::path> {
  static constexpr bool can_write = true;
  static constexpr bool can_read = true;
  static constexpr bool can_make_value = true;

  [[nodiscard]] static error write(writer& writer, const std::filesystem::path& value) {
    return writer.write_string(value.generic_string());
  }

  [[nodiscard]] static error read(reader& reader, std::filesystem::path& value) {
    return detail::read_filesystem_path(reader, value);
  }

  [[nodiscard]] static variant_result make_value(const std::filesystem::path& value) {
    return variant::from(value.generic_string());
  }
};

template <typename Duration> struct chrono_duration_codec_traits {
  static constexpr bool can_write = true;
  static constexpr bool can_read = true;
  static constexpr bool can_make_value = true;

  [[nodiscard]] static error write(writer& writer, const Duration& value) {
    return writer.write_i64(static_cast<std::int64_t>(value.count()));
  }

  [[nodiscard]] static error read(reader& reader, Duration& value) {
    return detail::read_chrono(reader, value);
  }

  [[nodiscard]] static variant_result make_value(const Duration& value) {
    return variant::from(static_cast<std::int64_t>(value.count()));
  }
};

template <>
struct codec_traits<std::chrono::nanoseconds>
    : chrono_duration_codec_traits<std::chrono::nanoseconds> {};
template <>
struct codec_traits<std::chrono::microseconds>
    : chrono_duration_codec_traits<std::chrono::microseconds> {};
template <>
struct codec_traits<std::chrono::milliseconds>
    : chrono_duration_codec_traits<std::chrono::milliseconds> {};
template <>
struct codec_traits<std::chrono::seconds> : chrono_duration_codec_traits<std::chrono::seconds> {};
template <>
struct codec_traits<std::chrono::minutes> : chrono_duration_codec_traits<std::chrono::minutes> {};
template <>
struct codec_traits<std::chrono::hours> : chrono_duration_codec_traits<std::chrono::hours> {};

/** @brief `system_clock::time_point` 按毫秒 epoch 整数读写。 */
template <> struct codec_traits<std::chrono::system_clock::time_point> {
  static constexpr bool can_write = true;
  static constexpr bool can_read = true;
  static constexpr bool can_make_value = true;

  [[nodiscard]] static error write(writer& writer,
                                   const std::chrono::system_clock::time_point& value) {
    return writer.write_i64(
        cap::detail::chrono_count<base::system_clock::time_point>::encode(value));
  }

  [[nodiscard]] static error read(reader& reader, std::chrono::system_clock::time_point& value) {
    return detail::read_chrono(reader, value);
  }

  [[nodiscard]] static variant_result
  make_value(const std::chrono::system_clock::time_point& value) {
    return variant::from(cap::detail::chrono_count<base::system_clock::time_point>::encode(value));
  }
};

/** @brief 绑定运行期值实例的序列化 codec 视图。 */
class CAORS_API codec_view final {
public:
  using ops_type = codec_ops;
  codec_view() noexcept = default;
  /** @brief 借用旧流式函数表与宿主，调用期间同时保护两者所属的注册层。 */
  codec_view(meta::type owner, const codec_ops* ops, meta::any_ref source) noexcept
      : owner_(std::move(owner)), ops_(ops), source_(std::move(source)) {}
  [[nodiscard]] bool valid() const noexcept;
  [[nodiscard]] explicit operator bool() const noexcept { return valid(); }
  [[nodiscard]] bool writable() const noexcept { return valid() && source_.writable(); }
  [[nodiscard]] meta::type get_type() const noexcept { return valid() ? owner_ : meta::type{}; }

  /** @brief 写出当前绑定值。 */
  [[nodiscard]] error write(const serialization::context& context, writer& writer) const;

  /** @brief 读入当前绑定值；只读 view 返回不支持。 */
  [[nodiscard]] error read(const serialization::context& context, reader& reader) const;

  /** @brief 从当前绑定值构造序列化中间值。 */
  [[nodiscard]] variant_result make_value(const serialization::context& context) const;

private:
  [[nodiscard]] bool matches_host() const noexcept;
  meta::type owner_{};
  const codec_ops* ops_{};
  meta::any_ref source_{};
};

/** @brief 序列化 codec 的类型级能力 facade。 */
class CAORS_API codec_capability final {
public:
  using ops_type = codec_ops;
  using view_type = codec_view;
  codec_capability() noexcept = default;
  explicit codec_capability(meta::type owner) noexcept;
  [[nodiscard]] bool valid() const noexcept;
  [[nodiscard]] explicit operator bool() const noexcept { return valid(); }
  [[nodiscard]] meta::type get_type() const noexcept { return valid() ? owner_ : meta::type{}; }
  [[nodiscard]] codec_view bind(meta::any_ref host) const noexcept {
    codec_view view{owner_, ops_, std::move(host)};
    return view.valid() ? std::move(view) : codec_view{};
  }

  [[nodiscard]] type_id type() const noexcept;
  [[nodiscard]] bool can_write() const noexcept;
  [[nodiscard]] bool can_read() const noexcept;
  [[nodiscard]] bool can_make_value() const noexcept;
  /** @brief 返回解码该类型前需要满足的外部条件。 */
  [[nodiscard]] decode_requirement requirement() const noexcept;

private:
  meta::type owner_{};
  const codec_ops* ops_{};
};

/** @brief 把运行期 C++ 值转换为序列化中间值。 */
[[nodiscard]] CAORS_API variant_result to_variant(const any& data);

/** @brief 把运行期 C++ 引用转换为序列化中间值。不可拷贝引用会返回不支持。 */
[[nodiscard]] CAORS_API variant_result to_variant(const any_ref& data);

/** @brief 按 meta 类型查询 codec capability。 */
[[nodiscard]] CAORS_API codec_capability find_codec(meta::type type);

/** @brief 按 C++ 类型查询静态 codec capability；类型不要求已经显式注册。 */
template <typename T> [[nodiscard]] codec_capability codec_of();

} // namespace caors::serialization

namespace caors::meta {
/** @brief 将旧类型查询转发到依赖序列化上下文的流式 Codec。 */
template <> struct type_capability_traits<serialization::codec_capability> {
  using result_type = serialization::codec_capability;
  static result_type get(const type& owner) noexcept { return serialization::find_codec(owner); }
  static const serialization::codec_ops* get_raw(const type& owner) noexcept {
    return owner.get_raw_ops<serialization::codec_ops>();
  }
  static bool has(const type& owner) noexcept { return get(owner).valid(); }
};
template <> struct capability_view_traits<serialization::codec_capability> {
  using result_type = serialization::codec_view;
  static constexpr bool supported = true;
  static result_type bind(any_ref host) {
    return serialization::find_codec(host.get_type()).bind(host);
  }
};
} // namespace caors::meta

namespace caors::serialization::detail {

/** @brief 从 codec 策略类型生成类型擦除函数表的 model。 */
template <typename Codec, typename T> struct codec_ops_model_from {
  using type = std::remove_cv_t<std::remove_reference_t<T>>;

  [[nodiscard]] static error write_with_context(const serialization::context& context,
                                                serialization::writer& writer, const any& source) {
    const type* stored = source.try_get<type>();
    if (stored == nullptr) {
      return {serialization::errc::invalid_type};
    }

    return Codec::write(context, writer, *stored);
  }

  [[nodiscard]] static error write_ref_with_context(const serialization::context& context,
                                                    serialization::writer& writer,
                                                    const any_ref& source) {
    const type* stored = source.try_get<type>();
    if (stored == nullptr) {
      return {serialization::errc::invalid_type};
    }

    return Codec::write(context, writer, *stored);
  }

  [[nodiscard]] static error write_without_context(const serialization::context&,
                                                   serialization::writer& writer,
                                                   const any& source) {
    const type* stored = source.try_get<type>();
    if (stored == nullptr) {
      return {serialization::errc::invalid_type};
    }

    return Codec::write(writer, *stored);
  }

  [[nodiscard]] static error write_ref_without_context(const serialization::context&,
                                                       serialization::writer& writer,
                                                       const any_ref& source) {
    const type* stored = source.try_get<type>();
    if (stored == nullptr) {
      return {serialization::errc::invalid_type};
    }

    return Codec::write(writer, *stored);
  }

  [[nodiscard]] static error read_with_context(const serialization::context& context,
                                               serialization::reader& reader,
                                               const any_ref& target) {
    type decoded{};
    error status = Codec::read(context, reader, decoded);
    if (status) {
      return status;
    }

    if (!target.try_set<type>(decoded)) {
      return {serialization::errc::unsupported};
    }

    return {};
  }

  [[nodiscard]] static error read_without_context(const serialization::context&,
                                                  serialization::reader& reader,
                                                  const any_ref& target) {
    type decoded{};
    error status = Codec::read(reader, decoded);
    if (status) {
      return status;
    }

    if (!target.try_set<type>(decoded)) {
      return {serialization::errc::unsupported};
    }

    return {};
  }

  [[nodiscard]] static variant_result make_value_with_context(const serialization::context& context,
                                                              const any& source) {
    const type* stored = source.try_get<type>();
    if (stored == nullptr) {
      return caors::unexpected{caors::error{serialization::errc::invalid_type}};
    }

    return Codec::make_value(context, *stored);
  }

  [[nodiscard]] static variant_result
  make_value_ref_with_context(const serialization::context& context, const any_ref& source) {
    const type* stored = source.try_get<type>();
    if (stored == nullptr) {
      return caors::unexpected{caors::error{serialization::errc::invalid_type}};
    }

    return Codec::make_value(context, *stored);
  }

  [[nodiscard]] static variant_result make_value_without_context(const serialization::context&,
                                                                 const any& source) {
    const type* stored = source.try_get<type>();
    if (stored == nullptr) {
      return caors::unexpected{caors::error{serialization::errc::invalid_type}};
    }

    return Codec::make_value(*stored);
  }

  [[nodiscard]] static variant_result make_value_ref_without_context(const serialization::context&,
                                                                     const any_ref& source) {
    const type* stored = source.try_get<type>();
    if (stored == nullptr) {
      return caors::unexpected{caors::error{serialization::errc::invalid_type}};
    }

    return Codec::make_value(*stored);
  }

  [[nodiscard]] static codec_ops make() {
    codec_ops data{};
    if constexpr (requires { Codec::requirement; }) {
      data.requirement = Codec::requirement;
    }

    if constexpr (Codec::can_write) {
      if constexpr (requires(const serialization::context& context, serialization::writer& writer,
                             const type& value) { Codec::write(context, writer, value); }) {
        data.write = &write_with_context;
        data.write_ref = &write_ref_with_context;
      } else if constexpr (requires(serialization::writer& writer, const type& value) {
                             Codec::write(writer, value);
                           }) {
        data.write = &write_without_context;
        data.write_ref = &write_ref_without_context;
      }
    }

    if constexpr (Codec::can_read) {
      if constexpr (requires(const serialization::context& context, serialization::reader& reader,
                             type& value) { Codec::read(context, reader, value); }) {
        data.read = &read_with_context;
      } else if constexpr (requires(serialization::reader& reader, type& value) {
                             Codec::read(reader, value);
                           }) {
        data.read = &read_without_context;
      }
    }

    if constexpr (Codec::can_make_value) {
      if constexpr (requires(const serialization::context& context, const type& value) {
                      Codec::make_value(context, value);
                    }) {
        data.make_value = &make_value_with_context;
        data.make_value_ref = &make_value_ref_with_context;
      } else if constexpr (requires(const type& value) { Codec::make_value(value); }) {
        data.make_value = &make_value_without_context;
        data.make_value_ref = &make_value_ref_without_context;
      }
    }

    return data;
  }

  inline static const codec_ops value = make();
};

/** @brief 从公开 `serialization::codec_traits<T>` 特化生成类型擦除函数表。 */
template <typename T> struct codec_ops_model {
  using type = std::remove_cv_t<std::remove_reference_t<T>>;
  using codec_type = serialization::codec_traits<type>;

  inline static const codec_ops value = codec_ops_model_from<codec_type, type>::value;
};

/** @brief 查询公开 codec 特化对应的静态操作表。 */
template <typename T> [[nodiscard]] const codec_ops* codec_ops_ptr_of() noexcept {
  using type = std::remove_cv_t<std::remove_reference_t<T>>;
  return codec_ops_model<type>::value.valid() ? &codec_ops_model<type>::value : nullptr;
}

} // namespace caors::serialization::detail

namespace caors::meta::capabilities {

/** @brief 让 `codec_traits<T>` 成为序列化 codec 的静态能力提供者。 */
template <typename T> struct static_capability<serialization::codec_ops, T> {
  [[nodiscard]] static const serialization::codec_ops* get() {
    return serialization::detail::codec_ops_ptr_of<T>();
  }
};

template <typename T>
struct module_static_capability_list<serialization_static_capability_module, T> {
  using type = type_list<serialization::codec_ops>;
};

} // namespace caors::meta::capabilities

namespace caors::serialization {

template <typename T> [[nodiscard]] codec_capability codec_of() {
  using type = std::remove_cv_t<std::remove_reference_t<T>>;
  return find_codec(meta::resolve<type>());
}

} // namespace caors::serialization

#endif
