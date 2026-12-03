// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/math.h"
#include "caors/serialization/codec.h"
#include "caors/serialization/error.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>
#include <utility>

namespace caors::math::detail {

using serialization::make_field;
using serialization::reader;

using serialization::writer;

template <typename T> [[nodiscard]] inline error read_floating(reader& reader, T& value) {
  double floating = 0.0;
  error status = reader.read_f64(floating);
  if (!status) {
    value = static_cast<T>(floating);
    return {};
  }

  std::int64_t signed_value = 0;
  status = reader.read_i64(signed_value);
  if (!status) {
    value = static_cast<T>(signed_value);
    return {};
  }

  std::uint64_t unsigned_value = 0;
  status = reader.read_u64(unsigned_value);
  if (!status) {
    value = static_cast<T>(unsigned_value);
    return {};
  }

  return status;
}

template <typename T> [[nodiscard]] inline error read_signed_integer(reader& reader, T& value) {
  std::int64_t raw = 0;
  const error status = reader.read_i64(raw);
  if (status) {
    return status;
  }
  if (raw < static_cast<std::int64_t>(std::numeric_limits<T>::min()) ||
      raw > static_cast<std::int64_t>(std::numeric_limits<T>::max())) {
    return {serialization::errc::invalid_argument};
  }

  value = static_cast<T>(raw);
  return {};
}

template <typename T> [[nodiscard]] inline error read_unsigned_integer(reader& reader, T& value) {
  std::uint64_t raw = 0;
  const error status = reader.read_u64(raw);
  if (status) {
    return status;
  }
  if (raw > static_cast<std::uint64_t>(std::numeric_limits<T>::max())) {
    return {serialization::errc::invalid_argument};
  }

  value = static_cast<T>(raw);
  return {};
}

template <typename T> [[nodiscard]] inline error read_scalar(reader& reader, T& value) {
  static_assert(std::is_arithmetic_v<T>, "math codec only supports arithmetic scalar types");

  if constexpr (std::is_floating_point_v<T>) {
    return read_floating(reader, value);
  } else if constexpr (std::is_signed_v<T>) {
    return read_signed_integer(reader, value);
  } else {
    return read_unsigned_integer(reader, value);
  }
}

template <typename T> [[nodiscard]] inline error write_scalar(writer& writer, T value) {
  static_assert(std::is_arithmetic_v<T>, "math codec only supports arithmetic scalar types");

  if constexpr (std::is_floating_point_v<T>) {
    return writer.write_f64(static_cast<double>(value));
  } else if constexpr (std::is_signed_v<T>) {
    return writer.write_i64(static_cast<std::int64_t>(value));
  } else {
    return writer.write_u64(static_cast<std::uint64_t>(value));
  }
}

template <typename T> [[nodiscard]] inline core::value make_scalar_value(T value) {
  static_assert(std::is_arithmetic_v<T>, "math codec only supports arithmetic scalar types");

  if constexpr (std::is_floating_point_v<T>) {
    return core::value{static_cast<double>(value)};
  } else if constexpr (std::is_signed_v<T>) {
    return core::value{static_cast<std::int64_t>(value)};
  } else {
    return core::value{static_cast<std::uint64_t>(value)};
  }
}

template <typename T>
[[nodiscard]] inline error write_scalar_array(writer& writer, const T* values, std::size_t size) {
  error status = writer.begin_array(size);
  if (status) {
    return status;
  }

  for (std::size_t index = 0; index < size; ++index) {
    status = writer.begin_element(index);
    if (status) {
      return status;
    }

    status = write_scalar(writer, values[index]);
    if (status) {
      return status;
    }

    status = writer.end_element();
    if (status) {
      return status;
    }
  }

  return writer.end_array();
}

template <typename T>
[[nodiscard]] inline error read_scalar_array(reader& reader, T* values, std::size_t expected) {
  std::size_t size = 0;
  error status = reader.begin_array(size);
  if (status) {
    return status;
  }

  if (size != expected) {
    return {serialization::errc::invalid_argument};
  }

  for (std::size_t index = 0; index < size; ++index) {
    status = reader.begin_element(index);
    if (status) {
      return status;
    }

    status = read_scalar(reader, values[index]);
    if (status) {
      return status;
    }

    status = reader.end_element();
    if (status) {
      return status;
    }
  }

  return reader.end_array();
}

template <typename T>
[[nodiscard]] inline result<core::value> make_scalar_array(const T* values, std::size_t size) {
  base::vector<core::sequence_element> elements;
  elements.reserve(size);
  for (std::size_t index = 0; index < size; ++index) {
    elements.push_back({{}, make_scalar_value(values[index])});
  }
  return core::value::sequence(core::sequence_mode::positional, elements);
}

[[nodiscard]] inline const auto& rect_fields() {
  static const std::array fields{
      serialization::field_schema{make_field("position")},
      serialization::field_schema{make_field("size")},
  };
  return fields;
}

[[nodiscard]] inline const auto& aabb_fields() {
  static const std::array fields{
      serialization::field_schema{make_field("min")},
      serialization::field_schema{make_field("max")},
  };
  return fields;
}

[[nodiscard]] inline const auto& ray_fields() {
  static const std::array fields{
      serialization::field_schema{make_field("origin")},
      serialization::field_schema{make_field("direction")},
  };
  return fields;
}

[[nodiscard]] inline const auto& sphere_fields() {
  static const std::array fields{
      serialization::field_schema{make_field("center")},
      serialization::field_schema{make_field("radius")},
  };
  return fields;
}

[[nodiscard]] inline const auto& plane_fields() {
  static const std::array fields{
      serialization::field_schema{make_field("normal")},
      serialization::field_schema{make_field("distance")},
  };
  return fields;
}

[[nodiscard]] inline const auto& frustum_fields() {
  static const std::array fields{
      serialization::field_schema{make_field("left")},
      serialization::field_schema{make_field("right")},
      serialization::field_schema{make_field("bottom")},
      serialization::field_schema{make_field("top")},
      serialization::field_schema{make_field("near")},
      serialization::field_schema{make_field("far")},
  };
  return fields;
}

} // namespace caors::math::detail

namespace caors::serialization {

/** @brief `math::vec2_t<T>` 按 `[x, y]` 数组读写。 */
template <typename T> struct codec_traits<math::vec2_t<T>> {
  static constexpr bool can_write = true;
  static constexpr bool can_read = true;
  static constexpr bool can_make_value = true;

  [[nodiscard]] static error write(writer& writer, math::vec2_t<T> value) {
    const T values[2]{value.x, value.y};
    return ::caors::math::detail::write_scalar_array(writer, values, 2);
  }

  [[nodiscard]] static error read(reader& reader, math::vec2_t<T>& value) {
    T values[2]{};
    const error status = ::caors::math::detail::read_scalar_array(reader, values, 2);
    if (status) {
      return status;
    }

    value = {values[0], values[1]};
    return {};
  }

  [[nodiscard]] static result<core::value> make_value(math::vec2_t<T> value) {
    const T values[2]{value.x, value.y};
    return ::caors::math::detail::make_scalar_array(values, 2);
  }
};

/** @brief `math::vec3_t<T>` 按 `[x, y, z]` 数组读写。 */
template <typename T> struct codec_traits<math::vec3_t<T>> {
  static constexpr bool can_write = true;
  static constexpr bool can_read = true;
  static constexpr bool can_make_value = true;

  [[nodiscard]] static error write(writer& writer, math::vec3_t<T> value) {
    const T values[3]{value.x, value.y, value.z};
    return ::caors::math::detail::write_scalar_array(writer, values, 3);
  }

  [[nodiscard]] static error read(reader& reader, math::vec3_t<T>& value) {
    T values[3]{};
    const error status = ::caors::math::detail::read_scalar_array(reader, values, 3);
    if (status) {
      return status;
    }

    value = {values[0], values[1], values[2]};
    return {};
  }

  [[nodiscard]] static result<core::value> make_value(math::vec3_t<T> value) {
    const T values[3]{value.x, value.y, value.z};
    return ::caors::math::detail::make_scalar_array(values, 3);
  }
};

/** @brief `math::vec4_t<T>` 按 `[x, y, z, w]` 数组读写。 */
template <typename T> struct codec_traits<math::vec4_t<T>> {
  static constexpr bool can_write = true;
  static constexpr bool can_read = true;
  static constexpr bool can_make_value = true;

  [[nodiscard]] static error write(writer& writer, math::vec4_t<T> value) {
    const T values[4]{value.x, value.y, value.z, value.w};
    return ::caors::math::detail::write_scalar_array(writer, values, 4);
  }

  [[nodiscard]] static error read(reader& reader, math::vec4_t<T>& value) {
    T values[4]{};
    const error status = ::caors::math::detail::read_scalar_array(reader, values, 4);
    if (status) {
      return status;
    }

    value = {values[0], values[1], values[2], values[3]};
    return {};
  }

  [[nodiscard]] static result<core::value> make_value(math::vec4_t<T> value) {
    const T values[4]{value.x, value.y, value.z, value.w};
    return ::caors::math::detail::make_scalar_array(values, 4);
  }
};

/** @brief `math::quat_t<T>` 按 `[x, y, z, w]` 数组读写，其中 `w` 是标量部分。 */
template <typename T> struct codec_traits<math::quat_t<T>> {
  static constexpr bool can_write = true;
  static constexpr bool can_read = true;
  static constexpr bool can_make_value = true;

  [[nodiscard]] static error write(writer& writer, math::quat_t<T> value) {
    const T values[4]{value.x, value.y, value.z, value.w};
    return ::caors::math::detail::write_scalar_array(writer, values, 4);
  }

  [[nodiscard]] static error read(reader& reader, math::quat_t<T>& value) {
    T values[4]{};
    const error status = ::caors::math::detail::read_scalar_array(reader, values, 4);
    if (status) {
      return status;
    }

    value = {values[0], values[1], values[2], values[3]};
    return {};
  }

  [[nodiscard]] static result<core::value> make_value(math::quat_t<T> value) {
    const T values[4]{value.x, value.y, value.z, value.w};
    return ::caors::math::detail::make_scalar_array(values, 4);
  }
};

/** @brief `math::mat3_t<T>` 按行主序 9 元素数组读写。 */
template <typename T> struct codec_traits<math::mat3_t<T>> {
  static constexpr bool can_write = true;
  static constexpr bool can_read = true;
  static constexpr bool can_make_value = true;

  [[nodiscard]] static error write(writer& writer, const math::mat3_t<T>& value) {
    return ::caors::math::detail::write_scalar_array(writer, value.values, 9);
  }

  [[nodiscard]] static error read(reader& reader, math::mat3_t<T>& value) {
    return ::caors::math::detail::read_scalar_array(reader, value.values, 9);
  }

  [[nodiscard]] static result<core::value> make_value(const math::mat3_t<T>& value) {
    return ::caors::math::detail::make_scalar_array(value.values, 9);
  }
};

/** @brief `math::mat4_t<T>` 按行主序 16 元素数组读写。 */
template <typename T> struct codec_traits<math::mat4_t<T>> {
  static constexpr bool can_write = true;
  static constexpr bool can_read = true;
  static constexpr bool can_make_value = true;

  [[nodiscard]] static error write(writer& writer, const math::mat4_t<T>& value) {
    return ::caors::math::detail::write_scalar_array(writer, value.values, 16);
  }

  [[nodiscard]] static error read(reader& reader, math::mat4_t<T>& value) {
    return ::caors::math::detail::read_scalar_array(reader, value.values, 16);
  }

  [[nodiscard]] static result<core::value> make_value(const math::mat4_t<T>& value) {
    return ::caors::math::detail::make_scalar_array(value.values, 16);
  }
};

/** @brief `math::rect_t<T>` 按 `{ position, size }` 对象读写。 */
template <typename T> struct codec_traits<math::rect_t<T>> {
  static constexpr bool can_write = true;
  static constexpr bool can_read = true;
  static constexpr bool can_make_value = true;

  [[nodiscard]] static error write(writer& writer, const math::rect_t<T>& value) {
    const auto& fields = ::caors::math::detail::rect_fields();
    error status = writer.begin_object();
    if (status) {
      return status;
    }

    status = writer.begin_field(fields[0]);
    if (status) {
      return status;
    }
    status = codec_traits<math::vec2_t<T>>::write(writer, value.position);
    if (status) {
      return status;
    }
    status = writer.end_field();
    if (status) {
      return status;
    }

    status = writer.begin_field(fields[1]);
    if (status) {
      return status;
    }
    status = codec_traits<math::vec2_t<T>>::write(writer, value.size);
    if (status) {
      return status;
    }
    status = writer.end_field();
    if (status) {
      return status;
    }

    return writer.end_object();
  }

  [[nodiscard]] static error read(reader& reader, math::rect_t<T>& value) {
    const auto& fields = ::caors::math::detail::rect_fields();
    error status = reader.begin_object(fields.size());
    if (status) {
      return status;
    }

    status = reader.begin_field(fields[0]);
    if (status) {
      return status;
    }
    status = codec_traits<math::vec2_t<T>>::read(reader, value.position);
    if (status) {
      return status;
    }
    status = reader.end_field();
    if (status) {
      return status;
    }

    status = reader.begin_field(fields[1]);
    if (status) {
      return status;
    }
    status = codec_traits<math::vec2_t<T>>::read(reader, value.size);
    if (status) {
      return status;
    }
    status = reader.end_field();
    if (status) {
      return status;
    }

    return reader.end_object();
  }

  [[nodiscard]] static result<core::value> make_value(const math::rect_t<T>& value) {
    result<core::value> position = codec_traits<math::vec2_t<T>>::make_value(value.position);
    if (position.failed()) {
      return position;
    }
    result<core::value> size = codec_traits<math::vec2_t<T>>::make_value(value.size);
    if (size.failed()) {
      return size;
    }

    base::vector<core::record_field> members;
    members.reserve(2);
    members.push_back(core::record_field{"position", *std::move(position)});
    members.push_back(core::record_field{"size", *std::move(size)});
    return core::value::record({}, members);
  }
};

/** @brief `math::aabb_t<T>` 按 `{ min, max }` 对象读写。 */
template <typename T> struct codec_traits<math::aabb_t<T>> {
  static constexpr bool can_write = true;
  static constexpr bool can_read = true;
  static constexpr bool can_make_value = true;

  [[nodiscard]] static error write(writer& writer, const math::aabb_t<T>& value) {
    const auto& fields = ::caors::math::detail::aabb_fields();
    error status = writer.begin_object();
    if (status) {
      return status;
    }

    status = writer.begin_field(fields[0]);
    if (status) {
      return status;
    }
    status = codec_traits<math::vec3_t<T>>::write(writer, value.min);
    if (status) {
      return status;
    }
    status = writer.end_field();
    if (status) {
      return status;
    }

    status = writer.begin_field(fields[1]);
    if (status) {
      return status;
    }
    status = codec_traits<math::vec3_t<T>>::write(writer, value.max);
    if (status) {
      return status;
    }
    status = writer.end_field();
    if (status) {
      return status;
    }

    return writer.end_object();
  }

  [[nodiscard]] static error read(reader& reader, math::aabb_t<T>& value) {
    const auto& fields = ::caors::math::detail::aabb_fields();
    error status = reader.begin_object(fields.size());
    if (status) {
      return status;
    }

    status = reader.begin_field(fields[0]);
    if (status) {
      return status;
    }
    status = codec_traits<math::vec3_t<T>>::read(reader, value.min);
    if (status) {
      return status;
    }
    status = reader.end_field();
    if (status) {
      return status;
    }

    status = reader.begin_field(fields[1]);
    if (status) {
      return status;
    }
    status = codec_traits<math::vec3_t<T>>::read(reader, value.max);
    if (status) {
      return status;
    }
    status = reader.end_field();
    if (status) {
      return status;
    }

    return reader.end_object();
  }

  [[nodiscard]] static result<core::value> make_value(const math::aabb_t<T>& value) {
    result<core::value> min = codec_traits<math::vec3_t<T>>::make_value(value.min);
    if (min.failed()) {
      return min;
    }
    result<core::value> max = codec_traits<math::vec3_t<T>>::make_value(value.max);
    if (max.failed()) {
      return max;
    }

    base::vector<core::record_field> members;
    members.reserve(2);
    members.push_back(core::record_field{"min", *std::move(min)});
    members.push_back(core::record_field{"max", *std::move(max)});
    return core::value::record({}, members);
  }
};

/** @brief `math::ray_t<T>` 按 `{ origin, direction }` 对象读写。 */
template <typename T> struct codec_traits<math::ray_t<T>> {
  static constexpr bool can_write = true;
  static constexpr bool can_read = true;
  static constexpr bool can_make_value = true;

  [[nodiscard]] static error write(writer& writer, const math::ray_t<T>& value) {
    const auto& fields = ::caors::math::detail::ray_fields();
    error status = writer.begin_object();
    if (status) {
      return status;
    }

    status = writer.begin_field(fields[0]);
    if (status) {
      return status;
    }
    status = codec_traits<math::vec3_t<T>>::write(writer, value.origin);
    if (status) {
      return status;
    }
    status = writer.end_field();
    if (status) {
      return status;
    }

    status = writer.begin_field(fields[1]);
    if (status) {
      return status;
    }
    status = codec_traits<math::vec3_t<T>>::write(writer, value.direction);
    if (status) {
      return status;
    }
    status = writer.end_field();
    if (status) {
      return status;
    }

    return writer.end_object();
  }

  [[nodiscard]] static error read(reader& reader, math::ray_t<T>& value) {
    const auto& fields = ::caors::math::detail::ray_fields();
    error status = reader.begin_object(fields.size());
    if (status) {
      return status;
    }

    status = reader.begin_field(fields[0]);
    if (status) {
      return status;
    }
    status = codec_traits<math::vec3_t<T>>::read(reader, value.origin);
    if (status) {
      return status;
    }
    status = reader.end_field();
    if (status) {
      return status;
    }

    status = reader.begin_field(fields[1]);
    if (status) {
      return status;
    }
    status = codec_traits<math::vec3_t<T>>::read(reader, value.direction);
    if (status) {
      return status;
    }
    status = reader.end_field();
    if (status) {
      return status;
    }

    return reader.end_object();
  }

  [[nodiscard]] static result<core::value> make_value(const math::ray_t<T>& value) {
    result<core::value> origin = codec_traits<math::vec3_t<T>>::make_value(value.origin);
    if (origin.failed()) {
      return origin;
    }
    result<core::value> direction = codec_traits<math::vec3_t<T>>::make_value(value.direction);
    if (direction.failed()) {
      return direction;
    }

    base::vector<core::record_field> members;
    members.reserve(2);
    members.push_back(core::record_field{"origin", *std::move(origin)});
    members.push_back(core::record_field{"direction", *std::move(direction)});
    return core::value::record({}, members);
  }
};

/** @brief `math::sphere_t<T>` 按 `{ center, radius }` 对象读写。 */
template <typename T> struct codec_traits<math::sphere_t<T>> {
  static constexpr bool can_write = true;
  static constexpr bool can_read = true;
  static constexpr bool can_make_value = true;

  [[nodiscard]] static error write(writer& writer, const math::sphere_t<T>& value) {
    const auto& fields = ::caors::math::detail::sphere_fields();
    error status = writer.begin_object();
    if (status) {
      return status;
    }

    status = writer.begin_field(fields[0]);
    if (status) {
      return status;
    }
    status = codec_traits<math::vec3_t<T>>::write(writer, value.center);
    if (status) {
      return status;
    }
    status = writer.end_field();
    if (status) {
      return status;
    }

    status = writer.begin_field(fields[1]);
    if (status) {
      return status;
    }
    status = ::caors::math::detail::write_scalar(writer, value.radius);
    if (status) {
      return status;
    }
    status = writer.end_field();
    if (status) {
      return status;
    }

    return writer.end_object();
  }

  [[nodiscard]] static error read(reader& reader, math::sphere_t<T>& value) {
    const auto& fields = ::caors::math::detail::sphere_fields();
    error status = reader.begin_object(fields.size());
    if (status) {
      return status;
    }

    status = reader.begin_field(fields[0]);
    if (status) {
      return status;
    }
    status = codec_traits<math::vec3_t<T>>::read(reader, value.center);
    if (status) {
      return status;
    }
    status = reader.end_field();
    if (status) {
      return status;
    }

    status = reader.begin_field(fields[1]);
    if (status) {
      return status;
    }
    status = ::caors::math::detail::read_scalar(reader, value.radius);
    if (status) {
      return status;
    }
    status = reader.end_field();
    if (status) {
      return status;
    }

    return reader.end_object();
  }

  [[nodiscard]] static result<core::value> make_value(const math::sphere_t<T>& value) {
    result<core::value> center = codec_traits<math::vec3_t<T>>::make_value(value.center);
    if (center.failed()) {
      return center;
    }

    base::vector<core::record_field> members;
    members.reserve(2);
    members.push_back(core::record_field{"center", *std::move(center)});
    members.push_back(
        core::record_field{"radius", ::caors::math::detail::make_scalar_value(value.radius)});
    return core::value::record({}, members);
  }
};

/** @brief `math::plane_t<T>` 按 `{ normal, distance }` 对象读写。 */
template <typename T> struct codec_traits<math::plane_t<T>> {
  static constexpr bool can_write = true;
  static constexpr bool can_read = true;
  static constexpr bool can_make_value = true;

  [[nodiscard]] static error write(writer& writer, const math::plane_t<T>& value) {
    const auto& fields = ::caors::math::detail::plane_fields();
    error status = writer.begin_object();
    if (status) {
      return status;
    }

    status = writer.begin_field(fields[0]);
    if (status) {
      return status;
    }
    status = codec_traits<math::vec3_t<T>>::write(writer, value.normal);
    if (status) {
      return status;
    }
    status = writer.end_field();
    if (status) {
      return status;
    }

    status = writer.begin_field(fields[1]);
    if (status) {
      return status;
    }
    status = ::caors::math::detail::write_scalar(writer, value.distance);
    if (status) {
      return status;
    }
    status = writer.end_field();
    if (status) {
      return status;
    }

    return writer.end_object();
  }

  [[nodiscard]] static error read(reader& reader, math::plane_t<T>& value) {
    const auto& fields = ::caors::math::detail::plane_fields();
    error status = reader.begin_object(fields.size());
    if (status) {
      return status;
    }

    status = reader.begin_field(fields[0]);
    if (status) {
      return status;
    }
    status = codec_traits<math::vec3_t<T>>::read(reader, value.normal);
    if (status) {
      return status;
    }
    status = reader.end_field();
    if (status) {
      return status;
    }

    status = reader.begin_field(fields[1]);
    if (status) {
      return status;
    }
    status = ::caors::math::detail::read_scalar(reader, value.distance);
    if (status) {
      return status;
    }
    status = reader.end_field();
    if (status) {
      return status;
    }

    return reader.end_object();
  }

  [[nodiscard]] static result<core::value> make_value(const math::plane_t<T>& value) {
    result<core::value> normal = codec_traits<math::vec3_t<T>>::make_value(value.normal);
    if (normal.failed()) {
      return normal;
    }

    base::vector<core::record_field> members;
    members.reserve(2);
    members.push_back(core::record_field{"normal", *std::move(normal)});
    members.push_back(
        core::record_field{"distance", ::caors::math::detail::make_scalar_value(value.distance)});
    return core::value::record({}, members);
  }
};

/** @brief `math::frustum_t<T>` 按六个命名平面对象读写。 */
template <typename T> struct codec_traits<math::frustum_t<T>> {
  static constexpr bool can_write = true;
  static constexpr bool can_read = true;
  static constexpr bool can_make_value = true;

  [[nodiscard]] static error write(writer& writer, const math::frustum_t<T>& value) {
    const auto& fields = ::caors::math::detail::frustum_fields();
    error status = writer.begin_object();
    if (status) {
      return status;
    }

    status = writer.begin_field(fields[0]);
    if (status) {
      return status;
    }
    status = codec_traits<math::plane_t<T>>::write(writer, value.left);
    if (status) {
      return status;
    }
    status = writer.end_field();
    if (status) {
      return status;
    }

    status = writer.begin_field(fields[1]);
    if (status) {
      return status;
    }
    status = codec_traits<math::plane_t<T>>::write(writer, value.right);
    if (status) {
      return status;
    }
    status = writer.end_field();
    if (status) {
      return status;
    }

    status = writer.begin_field(fields[2]);
    if (status) {
      return status;
    }
    status = codec_traits<math::plane_t<T>>::write(writer, value.bottom);
    if (status) {
      return status;
    }
    status = writer.end_field();
    if (status) {
      return status;
    }

    status = writer.begin_field(fields[3]);
    if (status) {
      return status;
    }
    status = codec_traits<math::plane_t<T>>::write(writer, value.top);
    if (status) {
      return status;
    }
    status = writer.end_field();
    if (status) {
      return status;
    }

    status = writer.begin_field(fields[4]);
    if (status) {
      return status;
    }
    status = codec_traits<math::plane_t<T>>::write(writer, value.near_plane);
    if (status) {
      return status;
    }
    status = writer.end_field();
    if (status) {
      return status;
    }

    status = writer.begin_field(fields[5]);
    if (status) {
      return status;
    }
    status = codec_traits<math::plane_t<T>>::write(writer, value.far_plane);
    if (status) {
      return status;
    }
    status = writer.end_field();
    if (status) {
      return status;
    }

    return writer.end_object();
  }

  [[nodiscard]] static error read(reader& reader, math::frustum_t<T>& value) {
    const auto& fields = ::caors::math::detail::frustum_fields();
    error status = reader.begin_object(fields.size());
    if (status) {
      return status;
    }

    status = reader.begin_field(fields[0]);
    if (status) {
      return status;
    }
    status = codec_traits<math::plane_t<T>>::read(reader, value.left);
    if (status) {
      return status;
    }
    status = reader.end_field();
    if (status) {
      return status;
    }

    status = reader.begin_field(fields[1]);
    if (status) {
      return status;
    }
    status = codec_traits<math::plane_t<T>>::read(reader, value.right);
    if (status) {
      return status;
    }
    status = reader.end_field();
    if (status) {
      return status;
    }

    status = reader.begin_field(fields[2]);
    if (status) {
      return status;
    }
    status = codec_traits<math::plane_t<T>>::read(reader, value.bottom);
    if (status) {
      return status;
    }
    status = reader.end_field();
    if (status) {
      return status;
    }

    status = reader.begin_field(fields[3]);
    if (status) {
      return status;
    }
    status = codec_traits<math::plane_t<T>>::read(reader, value.top);
    if (status) {
      return status;
    }
    status = reader.end_field();
    if (status) {
      return status;
    }

    status = reader.begin_field(fields[4]);
    if (status) {
      return status;
    }
    status = codec_traits<math::plane_t<T>>::read(reader, value.near_plane);
    if (status) {
      return status;
    }
    status = reader.end_field();
    if (status) {
      return status;
    }

    status = reader.begin_field(fields[5]);
    if (status) {
      return status;
    }
    status = codec_traits<math::plane_t<T>>::read(reader, value.far_plane);
    if (status) {
      return status;
    }
    status = reader.end_field();
    if (status) {
      return status;
    }

    return reader.end_object();
  }

  [[nodiscard]] static result<core::value> make_value(const math::frustum_t<T>& value) {
    result<core::value> left = codec_traits<math::plane_t<T>>::make_value(value.left);
    if (left.failed()) {
      return left;
    }
    result<core::value> right = codec_traits<math::plane_t<T>>::make_value(value.right);
    if (right.failed()) {
      return right;
    }
    result<core::value> bottom = codec_traits<math::plane_t<T>>::make_value(value.bottom);
    if (bottom.failed()) {
      return bottom;
    }
    result<core::value> top = codec_traits<math::plane_t<T>>::make_value(value.top);
    if (top.failed()) {
      return top;
    }
    result<core::value> near_plane = codec_traits<math::plane_t<T>>::make_value(value.near_plane);
    if (near_plane.failed()) {
      return near_plane;
    }
    result<core::value> far_plane = codec_traits<math::plane_t<T>>::make_value(value.far_plane);
    if (far_plane.failed()) {
      return far_plane;
    }

    base::vector<core::record_field> members;
    members.reserve(6);
    members.push_back(core::record_field{"left", *std::move(left)});
    members.push_back(core::record_field{"right", *std::move(right)});
    members.push_back(core::record_field{"bottom", *std::move(bottom)});
    members.push_back(core::record_field{"top", *std::move(top)});
    members.push_back(core::record_field{"near", *std::move(near_plane)});
    members.push_back(core::record_field{"far", *std::move(far_plane)});
    return core::value::record({}, members);
  }
};

} // namespace caors::serialization
