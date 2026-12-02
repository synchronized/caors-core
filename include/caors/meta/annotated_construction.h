// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_ANNOTATED_CONSTRUCTION_H_
#define CAORS_META_ANNOTATED_CONSTRUCTION_H_

#include "caors/meta/detail/constructor_access.h"
#include "caors/meta/registry_ref.h"

#include <array>

namespace caors::meta {

/** @brief 签名中的参数传递方式。构造期间允许借用只读参数或消费独占参数。 */
enum class constructor_parameter_mode { value, const_reference, rvalue_reference };

struct constructor_parameter {
  type_id native;
  constructor_parameter_mode mode;
  friend bool operator==(const constructor_parameter&, const constructor_parameter&) = default;
};

/** @brief 类型选择的原生构造入口。 */
enum class construction_source { constructor, factory };

namespace detail {

template <typename A> constexpr auto parameter_mode() {
  if constexpr (std::is_lvalue_reference_v<A>)
    return constructor_parameter_mode::const_reference;
  else if constexpr (std::is_rvalue_reference_v<A>)
    return constructor_parameter_mode::rvalue_reference;
  else
    return constructor_parameter_mode::value;
}

template <typename A> decltype(auto) constructor_argument(any& candidate) {
  using U = std::remove_cvref_t<A>;
  if constexpr (std::is_lvalue_reference_v<A> ||
                (!std::is_reference_v<A> && !std::is_move_constructible_v<U>))
    return *candidate.try_get<U>();
  else
    return std::move(*candidate.try_get_mutable<U>());
}

} // namespace detail

/** @brief 可执行的精确构造签名，借用所属注册代及原生模块。 */
class native_construction final {
public:
  [[nodiscard]] type_id owner() const noexcept { return owner_; }
  [[nodiscard]] std::span<const constructor_parameter> parameters() const noexcept {
    return parameters_;
  }

  /** @brief 区分构造函数和显式登记的工厂。 */
  [[nodiscard]] construction_source source() const noexcept { return source_; }
  /** @brief 返回此签名独立拥有的只读注解。 */
  [[nodiscard]] const metadata_set& metadata() const noexcept { return metadata_; }

  /** @brief 按已登记签名调用构造函数。参数须为同代的独立候选，按值和右值参数可被消费。
   * 构造函数不得保存对临时参数的引用，原生异常原样传播。结果资源须活过返回对象。
   */
  [[nodiscard]] result<any> invoke(const registry_ref& registry, type target,
                                   std::span<any> arguments, memory_resource* resource) const {
    if (!registry.owns(target) || target.id() != owner_ || arguments.size() != parameters_.size())
      return unexpected{error{registration_errc::invalid_argument}};
    const auto signatures = target.constructions();
    if (index_ >= signatures.size() || &signatures[index_] != this)
      return unexpected{error{registration_errc::invalid_argument}};
    for (std::size_t i = 0; i < arguments.size(); ++i) {
      const auto actual = arguments[i].get_type();
      if (!registry.owns(actual) || actual.id() != parameters_[i].native)
        return unexpected{error{registration_errc::invalid_type}};
    }
    return invoke_(std::move(target), arguments, resource);
  }

private:
  friend class registry_builder;
  friend class detail::type_record;
  using invoker = result<any> (*)(meta::type, std::span<any>, memory_resource*);
  native_construction(type_id owner, std::span<const constructor_parameter> parameters,
                      invoker call, construction_source source, memory_resource& resource)
      : owner_(owner), parameters_(parameters), invoke_(call), source_(source),
        metadata_(resource) {}

  template <typename T, typename... A>
  static native_construction
  describe(memory_resource& resource, invoker call,
           construction_source source = construction_source::constructor) {
    static_assert(std::is_nothrow_destructible_v<T>);
    static_assert(
        ((!std::is_volatile_v<std::remove_reference_t<A>> &&
          (!std::is_lvalue_reference_v<A> || std::is_const_v<std::remove_reference_t<A>>) &&
          (!std::is_rvalue_reference_v<A> || !std::is_const_v<std::remove_reference_t<A>>)) &&
         ...));
    static const std::array<constructor_parameter, sizeof...(A)> parameters{
        {{runtime_type_of<std::remove_cvref_t<A>>(), detail::parameter_mode<A>()}...}};
    return {runtime_type_of<T>(), parameters, call, source, resource};
  }

  template <typename T, typename... A>
  static native_construction make(memory_resource& record_resource) {
    return describe<T, A...>(
        record_resource,
        [](meta::type type, std::span<any> args, memory_resource* resource) -> result<any> {
          return [&]<std::size_t... I>(std::index_sequence<I...>) {
            return detail::constructor_access::emplace<T>(
                std::move(type), resource, detail::constructor_argument<A>(args[I])...);
          }(std::index_sequence_for<A...>{});
        });
  }

  template <typename T, auto Factory, typename R, typename... A>
  static native_construction make_factory(memory_resource& record_resource, R (*)(A...)) {
    static_assert(Factory != nullptr);
    return describe<T, A...>(
        record_resource,
        [](meta::type type, std::span<any> args, memory_resource* resource) -> result<any> {
          auto call = [&]<std::size_t... I>(std::index_sequence<I...>) -> R {
            return Factory(detail::constructor_argument<A>(args[I])...);
          };
          if constexpr (std::same_as<R, T>) {
            return detail::constructor_access::generate<T>(std::move(type), resource, [&]() -> T {
              return call(std::index_sequence_for<A...>{});
            });
          } else {
            static_assert(std::same_as<R, result<T, typename R::error_type>>);
            auto produced = call(std::index_sequence_for<A...>{});
            if (!produced)
              return unexpected{error{std::move(produced).error()}};
            if constexpr (std::is_move_constructible_v<T>)
              return detail::constructor_access::emplace<T>(std::move(type), resource,
                                                            std::move(*produced));
            else
              return detail::constructor_access::emplace<T>(std::move(type), resource,
                                                            std::as_const(*produced));
          }
        },
        construction_source::factory);
  }

  type_id owner_;
  std::span<const constructor_parameter> parameters_;
  invoker invoke_;
  construction_source source_;
  std::size_t index_{};
  metadata_set metadata_;
};
} // namespace caors::meta

#endif
