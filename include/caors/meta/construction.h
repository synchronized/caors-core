// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/result.h"
#include "caors/meta/call/argument.h"
#include "caors/meta/call/match_kind.h"

#include <optional>

namespace caors::meta {
namespace detail {
struct construction_data;
}

/** @brief 类型选择的原生构造入口。 */
enum class construction_source { constructor, factory };

/** @brief 可按值复制的构造签名句柄。注册代及原生模块须活过句柄的使用。 */
class construction final {
public:
  using resource_factory_fn = void* (*)(caors::memory::memory_resource*);
  using resource_destroy_fn = void (*)(caors::memory::memory_resource*, void*) noexcept;

  [[nodiscard]] CAORS_API type_id owner() const noexcept;
  [[nodiscard]] CAORS_API std::span<const parameter_descriptor> parameters() const noexcept;

  /** @brief 区分构造函数和显式登记的工厂。 */
  [[nodiscard]] CAORS_API construction_source source() const noexcept;
  /** @brief 借用此签名在注册表中保存的只读注解。 */
  [[nodiscard]] CAORS_API const metadata_set& metadata() const noexcept;

  /** @brief 按本签名调用构造或工厂。冻结注册表要求目标与实参属于同一代；
   * 校验成功后才允许消费右值。工厂错误原样返回，结果资源须活过返回对象。
   */
  [[nodiscard]] CAORS_API result<any>
  invoke(type target, std::span<const argument> arguments = {},
         caors::memory::memory_resource* resource = nullptr) const;

  /** @brief 调用构造或工厂。参数须为同代的独立候选，按值和右值参数可被消费。
   * 构造函数不得保存对临时参数的引用，原生异常原样传播。结果资源须活过返回对象。
   */
  [[nodiscard]] CAORS_API result<any> invoke(const registry_ref& registry, type target,
                                             std::span<any> arguments,
                                             caors::memory::memory_resource* resource) const;

private:
  friend class construction_range;
  friend struct detail::member_projection<construction, detail::construction_data>;
  explicit construction(const detail::construction_data& data) noexcept : data_(&data) {}

  [[nodiscard]] bool belongs_to(type target) const noexcept;
  [[nodiscard]] bool matches(std::span<const argument> args) const noexcept;
  [[nodiscard]] result<any> call_resource_factory(type target,
                                                  caors::memory::memory_resource* resource) const;

  const detail::construction_data* data_;
};

/** @brief 借用唯一匹配的构造签名，或报告无匹配、歧义。 */
class construction_match_result final {
public:
  [[nodiscard]] match_kind kind() const noexcept { return kind_; }
  [[nodiscard]] bool matched() const noexcept { return signature_.has_value(); }
  [[nodiscard]] bool is_ambiguous() const noexcept { return kind_ == match_kind::ambiguous; }
  [[nodiscard]] explicit operator bool() const noexcept { return matched(); }
  /** @brief 按值取得签名。调用前须确认匹配成功。 */
  [[nodiscard]] construction value() const { return signature_.value(); }

private:
  friend class construction_range;
  construction_match_result(match_kind kind, std::optional<construction> signature) noexcept
      : kind_(kind), signature_(signature) {}

  match_kind kind_;
  std::optional<construction> signature_;
};

namespace detail {
template <> struct member_projection<construction, construction_data> {
  const construction_data* first{};
  CAORS_API construction operator()(std::size_t index) const noexcept;
};
} // namespace detail

/** @brief 按登记顺序遍历和匹配构造及工厂签名。所属注册代须活过视图和签名。 */
class construction_range final : public detail::member_range<construction, detail::construction_data> {
  using base = detail::member_range<construction, detail::construction_data>;

public:
  construction_range() noexcept = default;
  /** @brief 按来源和位置实参精确匹配。冻结后要求实参属于同代，查询不会消费实参。 */
  [[nodiscard]] CAORS_API construction_match_result
  match(construction_source source, std::span<const argument> arguments = {}) const noexcept;

private:
  friend class type;
  construction_range(const registry* context, std::span<const detail::construction_data> records) noexcept;
  const registry* registry_{};
};
} // namespace caors::meta
