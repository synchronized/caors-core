// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/guid.h"
#include "caors/containers/string.h"
#include "caors/containers/vector.h"
#include "caors/core/byte_buffer.h"

#include <concepts>
#include <cstdint>
#include <optional>
#include <ranges>
#include <variant>

namespace caors {

/** @brief 不可变数据值的逻辑种类。枚举序号仅用于进程内分派。 */
enum class value_kind {
  null,
  boolean,
  int64,
  uint64,
  float32,
  float64,
  guid,
  string,
  binary,
  record,
  sequence,
  map,
  tagged,
  set
};
/** @brief 判断逻辑种类能否作为映射键或集合元素，Schema 与原生存档计划共用此规则。 */
[[nodiscard]] constexpr bool is_map_key_kind(value_kind kind) noexcept {
  return kind == value_kind::int64 || kind == value_kind::uint64 || kind == value_kind::string ||
         kind == value_kind::guid;
}

/** @brief 序列的位置或 GUID 身份模式，空序列保留其模式。 */
enum class sequence_mode { positional, identified };
/** @brief 全局分支标记，id 必须非 nil。 */
struct global_tag {
  caors::guid id;
  bool operator==(const global_tag&) const = default;
};
/** @brief 域内分支标记，domain 非 nil，id 可为零。 */
struct scoped_tag {
  caors::guid domain;
  std::uint32_t id;
  bool operator==(const scoped_tag&) const = default;
};
using value_tag = std::variant<global_tag, scoped_tag>;

struct record_field;
struct sequence_element;
struct map_entry;
struct value_record;
struct value_sequence;
struct value_set;
struct value_map;
struct tagged_value;

/** @brief 可复制的不可变数据树。子节点可独立持有，复合载荷在长期堆上共享。 */
class value final {
public:
  value() noexcept = default;
  template <std::same_as<bool> T> explicit value(T v) noexcept : data_(v) {}
  template <std::signed_integral T>
    requires(sizeof(T) <= sizeof(std::int64_t))
  explicit value(T v) noexcept : data_(static_cast<std::int64_t>(v)) {}
  template <std::unsigned_integral T>
    requires(!std::same_as<T, bool> && sizeof(T) <= sizeof(std::uint64_t))
  explicit value(T v) noexcept : data_(static_cast<std::uint64_t>(v)) {}
  explicit value(float v) noexcept : data_(v) {}
  explicit value(double v) noexcept : data_(v) {}
  explicit value(caors::guid v) noexcept : data_(v) {}
  /** @brief 复制 UTF-8 文本，保留内嵌零字节。无效编码返回 invalid_argument。 */
  [[nodiscard]] static CAORS_API result<value> text(std::string_view input);
  explicit value(caors::shared_byte_buffer bytes) noexcept : data_(std::move(bytes)) {}
  value(const value&) = default;
  value(value&& other) noexcept : data_(std::move(other.data_)) { other.data_.emplace<0>(); }
  value& operator=(value next) noexcept {
    data_ = std::move(next.data_);
    return *this;
  }

  /** @brief 复制字段并按字节名称排序；非法 UTF-8 或重复名称返回错误。nil type 表示无类型记录。 */
  [[nodiscard]] static CAORS_API result<value> record(caors::guid type,
                                                      std::span<const record_field> fields);
  /** @brief 复制普通序列的值，无需为每项提供 nil GUID。 */
  [[nodiscard]] static CAORS_API result<value> sequence(std::span<const value> values);
  /** @brief 复制有序元素。身份模式要求每项有唯一非 nil GUID，位置模式要求所有 GUID 为 nil。 */
  [[nodiscard]] static CAORS_API result<value> sequence(sequence_mode mode,
                                                        std::span<const sequence_element> elements);
  /** @brief 按严格键序发布集合。重复元素或不合法的键种类会失败。 */
  [[nodiscard]] static CAORS_API result<value> set(std::span<const value> elements);
  /** @brief 复制映射并规范排序。键限于有符号或无符号整数、字符串和
   * GUID，大小写和整数种类参与判等。 */
  [[nodiscard]] static CAORS_API result<value> map(std::span<const map_entry> entries);
  /** @brief 包装分支和不可变内容。全局或域 GUID 为 nil 时返回错误。 */
  [[nodiscard]] static CAORS_API result<value> tagged(value_tag tag, value content);

  [[nodiscard]] value_kind kind() const noexcept { return static_cast<value_kind>(data_.index()); }
  /** @brief 判断当前种类是否可以作为映射键或集合元素。 */
  [[nodiscard]] CAORS_API bool is_map_key() const noexcept;
  /** @brief 取得确切类型的标量或二进制值，种类不符时返回空指针。指针借用当前句柄。 */
  template <typename T>
    requires(std::same_as<T, bool> || std::same_as<T, std::int64_t> ||
             std::same_as<T, std::uint64_t> || std::same_as<T, float> || std::same_as<T, double> ||
             std::same_as<T, caors::guid> || std::same_as<T, caors::shared_byte_buffer>)
  [[nodiscard]] const T* get_if() const noexcept {
    return std::get_if<T>(&data_);
  }
  /** @brief 获取只读共享载荷，种类不符时返回空指针；引用在持有载荷期间有效。 */
  [[nodiscard]] const caors::string* as_string() const noexcept {
    return payload<caors::string>();
  }
  [[nodiscard]] const value_record* as_record() const noexcept { return payload<value_record>(); }
  [[nodiscard]] const value_sequence* as_sequence() const noexcept {
    return payload<value_sequence>();
  }
  /** @brief 借用规范排序的集合，其他种类返回空指针。 */
  [[nodiscard]] const value_set* as_set() const noexcept { return payload<value_set>(); }
  [[nodiscard]] const value_map* as_map() const noexcept { return payload<value_map>(); }
  [[nodiscard]] const tagged_value* as_tagged() const noexcept { return payload<tagged_value>(); }
  /** @brief 按名称借用记录字段；非记录或字段缺失时返回空指针。 */
  [[nodiscard]] CAORS_API const record_field* find_field(std::string_view name) const noexcept;
  /** @brief 严格结构相等。同种浮点中的 NaN 相等，正负零相等。 */
  [[nodiscard]] CAORS_API bool operator==(const value& other) const noexcept;
  /** @brief 进程内结构哈希，与严格相等一致。 */
  [[nodiscard]] CAORS_API std::size_t hash() const noexcept;

private:
  template <typename T> explicit value(std::shared_ptr<const T> ptr) : data_(std::move(ptr)) {}
  template <typename T> const T* payload() const noexcept {
    auto ptr = std::get_if<std::shared_ptr<const T>>(&data_);
    return ptr ? ptr->get() : nullptr;
  }
  std::variant<std::monostate, bool, std::int64_t, std::uint64_t, float, double, caors::guid,
               std::shared_ptr<const caors::string>, caors::shared_byte_buffer,
               std::shared_ptr<const value_record>, std::shared_ptr<const value_sequence>,
               std::shared_ptr<const value_map>, std::shared_ptr<const tagged_value>,
               std::shared_ptr<const value_set>>
      data_;
};

/** @brief 拥有字段名称与值。 */
struct record_field {
  caors::string name;
  value content;
  bool operator==(const record_field&) const = default;
};
/** @brief 序列项及其可选身份。 */
struct sequence_element {
  caors::guid identity;
  value content;
  bool operator==(const sequence_element&) const = default;
};
/** @brief 映射的严格键与值。 */
struct map_entry {
  value key;
  value content;
  bool operator==(const map_entry&) const = default;
};
/** @brief 记录只读视图，字段按名称排序。 */
struct value_record {
  caors::guid type;
  caors::vector<record_field> fields;
  bool operator==(const value_record&) const = default;
};
/** @brief 序列只读视图，保留原始顺序与模式。 */
struct value_sequence {
  /** @brief 返回序列模式，空序列仍保留创建时的模式。 */
  [[nodiscard]] sequence_mode mode() const noexcept {
    return storage_.index() == 0 ? sequence_mode::positional : sequence_mode::identified;
  }
  /** @brief 返回元素个数。 */
  [[nodiscard]] std::size_t size() const noexcept { return std::visit([](const auto& items) { return items.size(); }, storage_); }
  /** @brief 判断序列是否为空，空序列仍保留原有模式。 */
  [[nodiscard]] bool empty() const noexcept { return size() == 0; }
  /** @brief 借用下标处的值，要求 i 小于 size()。 */
  [[nodiscard]] const value& operator[](std::size_t i) const noexcept {
    if (const auto* values = std::get_if<0>(&storage_))
      return (*values)[i];
    return std::get<1>(storage_)[i].content;
  }
  /** @brief 越界返回空指针，合法的 null 值仍返回非空指针。 */
  [[nodiscard]] const value* at(std::size_t i) const noexcept {
    return i < size() ? &(*this)[i] : nullptr;
  }
  /** @brief 越界返回空，位置序列的合法元素返回 nil。 */
  [[nodiscard]] std::optional<guid> identity_at(std::size_t i) const noexcept {
    if (i >= size())
      return {};
    if (const auto* entries = std::get_if<1>(&storage_))
      return (*entries)[i].identity;
    return guid{};
  }
  /** @brief 线性查找身份。位置序列、nil 和未命中均返回空。 */
  [[nodiscard]] std::optional<std::size_t> index_of(guid identity) const noexcept {
    const auto* entries = std::get_if<1>(&storage_);
    if (!entries || !identity)
      return {};
    for (std::size_t i = 0; i < entries->size(); ++i)
      if ((*entries)[i].identity == identity)
        return i;
    return {};
  }
  /** @brief 按引用遍历值，不保证连续。范围和元素引用均借用序列，须保留其载荷。 */
  [[nodiscard]] auto values() const& {
    return std::views::iota(std::size_t{}, size()) |
           std::views::transform([this](std::size_t i) -> const value& { return (*this)[i]; });
  }
  auto values() const&& = delete;
  bool operator==(const value_sequence&) const = default;

private:
  friend class value;
  explicit value_sequence(caors::vector<value> items) : storage_(std::move(items)) {}
  explicit value_sequence(caors::vector<sequence_element> items) : storage_(std::move(items)) {}
  std::variant<caors::vector<value>, caors::vector<sequence_element>> storage_;
};
/** @brief 映射只读视图，键按种类与内容排序。 */
struct value_map {
  caors::vector<map_entry> entries;
  bool operator==(const value_map&) const = default;
};

/** @brief 不可变集合载荷，元素唯一且按逻辑键序排列。 */
struct value_set {
  caors::vector<value> elements;
  bool operator==(const value_set&) const = default;
};
/** @brief 标记分支及其不可变内容。 */
struct tagged_value {
  value_tag tag;
  value content;
  bool operator==(const tagged_value&) const = default;
};

} // namespace caors
