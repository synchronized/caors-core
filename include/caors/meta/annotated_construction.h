// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_ANNOTATED_CONSTRUCTION_H_
#define CAORS_META_ANNOTATED_CONSTRUCTION_H_

#include "caors/meta/registry_ref.h"
#include "caors/meta/value/any.h"

#include <array>

namespace caors::meta {

/** @brief 签名中的参数传递方式。构造期间允许借用只读参数或消费独占参数。 */
enum class constructor_parameter_mode { value, const_reference, rvalue_reference };

struct constructor_parameter {
  type_id native;
  constructor_parameter_mode mode;
};

/** @brief 类型选择的原生构造入口。 */
enum class construction_source { constructor, factory };
template <typename M, construction_source Source> class annotated_construction;

namespace detail {

/** @brief 在 Any 的最终存储上构造对象。对象一经构造即由返回值持有。 */
struct constructor_access {
private:
  template <typename, construction_source> friend class meta::annotated_construction;
  template <typename T> static any prepare(meta::type type, memory_resource* resource) {
    any result;
    result.type_ = std::move(type);
    result.resource_ = resource ? resource : &base::default_resource();
    result.resource_destroy_ = [](memory_resource* r, void* p) noexcept {
      memory::destroy(static_cast<T*>(p), r);
    };
    result.mode_ = any::storage_mode::resource_value;
    return result;
  }

  template <typename T, typename... A>
  static any emplace(meta::type type, memory_resource* resource, A&&... args) {
    auto result = prepare<T>(std::move(type), resource);
    result.data_ = memory::make<T>(result.resource_, std::forward<A>(args)...);
    return result;
  }

  template <typename T, typename Generate>
  static any generate(meta::type type, memory_resource* resource, Generate&& generate) {
    auto result = prepare<T>(std::move(type), resource);
    auto storage = memory::allocate_block(sizeof(T), alignof(T), result.resource_);
    // 在最终地址直接初始化不可移动对象；工厂抛异常时分配块自动释放。
    ::new (storage.data()) T(generate());
    result.data_ = storage.release();
    return result;
  }
};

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

  /** @brief 按已登记签名调用构造函数。参数须为同代的独立候选，按值和右值参数可被消费。
   * 构造函数不得保存对临时参数的引用，原生异常原样传播。结果资源须活过返回对象。
   */
  [[nodiscard]] result<any> invoke(const registry_ref& registry, type target,
                                   std::span<any> arguments, memory_resource* resource) const {
    if (!registry.owns(target) || target.id() != owner_ || locate_(target) != this ||
        arguments.size() != parameters_.size())
      return unexpected{error{registration_errc::invalid_argument}};
    for (std::size_t i = 0; i < arguments.size(); ++i) {
      const auto actual = arguments[i].get_type();
      if (!registry.owns(actual) || actual.id() != parameters_[i].native)
        return unexpected{error{registration_errc::invalid_type}};
    }
    return invoke_(std::move(target), arguments, resource);
  }

private:
  template <typename, construction_source> friend class annotated_construction;
  using invoker = result<any> (*)(meta::type, std::span<any>, memory_resource*);
  using locator = const native_construction* (*)(const type&) noexcept;
  native_construction(type_id owner, std::span<const constructor_parameter> parameters,
                      invoker call, locator locate)
      : owner_(owner), parameters_(parameters), invoke_(call), locate_(locate) {}
  type_id owner_;
  std::span<const constructor_parameter> parameters_;
  invoker invoke_;
  locator locate_;
};

/** @brief 元信息与选定的原生构造签名共享注册代寿命。 */
template <typename M, construction_source Source> class annotated_construction final {
public:
  [[nodiscard]] const M& annotation() const noexcept { return annotation_; }
  [[nodiscard]] const native_construction& signature() const noexcept { return signature_; }

private:
  friend class registry_builder;
  annotated_construction(M annotation, native_construction signature)
      : annotation_(std::move(annotation)), signature_(signature) {}

  template <typename T, typename... A>
  static annotated_construction describe(M annotation, native_construction::invoker call) {
    static_assert(std::is_nothrow_destructible_v<T>);
    static_assert(
        ((!std::is_volatile_v<std::remove_reference_t<A>> &&
          (!std::is_lvalue_reference_v<A> || std::is_const_v<std::remove_reference_t<A>>) &&
          (!std::is_rvalue_reference_v<A> || !std::is_const_v<std::remove_reference_t<A>>)) &&
         ...));
    static const std::array<constructor_parameter, sizeof...(A)> parameters{
        {{detail::static_type_id<std::remove_cvref_t<A>>(), detail::parameter_mode<A>()}...}};
    return {std::move(annotation),
            native_construction{detail::static_type_id<T>(), parameters, call,
                                [](const type& target) noexcept -> const native_construction* {
                                  const auto* metadata =
                                      target.get_raw_ops<annotated_construction>();
                                  return metadata ? &metadata->signature() : nullptr;
                                }}};
  }

  template <typename T, typename... A> static annotated_construction make(M annotation) {
    return describe<T, A...>(
        std::move(annotation),
        [](meta::type type, std::span<any> args, memory_resource* resource) -> result<any> {
          return [&]<std::size_t... I>(std::index_sequence<I...>) {
            return detail::constructor_access::emplace<T>(
                std::move(type), resource, detail::constructor_argument<A>(args[I])...);
          }(std::index_sequence_for<A...>{});
        });
  }

  template <typename T, auto Factory, typename R, typename... A>
  static annotated_construction make_factory(M annotation, R (*)(A...)) {
    static_assert(Factory != nullptr);
    return describe<T, A...>(
        std::move(annotation),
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
        });
  }

  M annotation_;
  native_construction signature_;
};

template <typename M>
using annotated_constructor = annotated_construction<M, construction_source::constructor>;
template <typename M>
using annotated_factory = annotated_construction<M, construction_source::factory>;

} // namespace caors::meta
#endif
