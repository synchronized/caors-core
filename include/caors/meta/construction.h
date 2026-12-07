// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/result.h"
#include "caors/meta/call/argument.h"

namespace caors::registration {
template <typename T> class type_builder;
}

namespace caors::meta {

/** @brief 类型选择的原生构造入口。 */
enum class construction_source { constructor, factory };

/** @brief 可执行的精确构造签名，借用所属注册代及原生模块。 */
class construction final {
public:
  using resource_factory_fn = void* (*)(caors::memory::memory_resource*);
  using resource_destroy_fn = void (*)(caors::memory::memory_resource*, void*) noexcept;

  [[nodiscard]] type_id owner() const noexcept { return owner_; }
  [[nodiscard]] std::span<const parameter_descriptor> parameters() const noexcept {
    return parameters_;
  }

  /** @brief 区分构造函数和显式登记的工厂。 */
  [[nodiscard]] construction_source source() const noexcept { return source_; }
  /** @brief 返回此签名独立拥有的只读注解。 */
  [[nodiscard]] const metadata_set& metadata() const noexcept { return metadata_; }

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
  friend class registry_builder;
  friend class type;
  template <typename T> friend class caors::registration::type_builder;

  [[nodiscard]] bool belongs_to(type target) const noexcept {
    const auto signatures = target.constructions();
    return target.id() == owner_ && index_ < signatures.size() && &signatures[index_] == this;
  }

  [[nodiscard]] result<any> call_resource_factory(type target,
                                                  caors::memory::memory_resource* resource) const;

  [[nodiscard]] bool matches(std::span<const argument> args) const noexcept {
    return matches_ ? matches_(args) : args.empty();
  }

  template <typename T>
  static construction make_resource_factory(caors::memory::memory_resource& record_resource,
                                            resource_factory_fn create,
                                            resource_destroy_fn destroy);

  friend struct detail::type_data;
  using invoker = result<any> (*)(meta::type, std::span<any>, caors::memory::memory_resource*);
  construction(type_id owner, std::span<const parameter_descriptor> parameters, invoker call,
               construction_source source, caors::memory::memory_resource& resource)
      : owner_(owner), parameters_(parameters), invoke_(call), source_(source),
        metadata_(resource) {}

  template <typename T, typename... A, typename Call>
  static construction describe(caors::memory::memory_resource& resource, Call call,
                               construction_source source = construction_source::constructor);

  template <typename T, typename... A>
  static construction make(caors::memory::memory_resource& record_resource);

  template <typename T, typename... A>
  static construction make_constructor(caors::memory::memory_resource& record_resource);

  template <typename T, auto Factory, typename R, typename... A>
  static construction make_factory(caors::memory::memory_resource& record_resource, R (*)(A...));

  type_id owner_;
  std::span<const parameter_descriptor> parameters_;
  invoker invoke_;
  result<any> (*invoke_borrowed_)(type, std::span<const argument>,
                                  caors::memory::memory_resource*){};
  bool (*matches_)(std::span<const argument>){};
  resource_factory_fn resource_factory_{};
  resource_destroy_fn destroy_{};
  construction_source source_;
  std::size_t index_{};
  metadata_set metadata_;
};
} // namespace caors::meta
