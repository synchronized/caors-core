// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_PROXY_H_
#define CAORS_META_PROXY_H_

#include "caors/meta/cap/type_capability_base.h"
#include "caors/meta/detail/call_guard.h"
#include "caors/meta/detail/capability_data.h"
#include "caors/meta/error.h"
#include "caors/meta/static_capability.h"
#include "caors/meta/type.h"
#include "caors/meta/value/any_ref.h"

#include <cstddef>
#include <tuple>
#include <type_traits>
#include <utility>

namespace caors::meta {

/**
 * @brief C++ 类型到 capability ops 的声明式 model 扩展点。
 *
 * 默认没有 model。用户可以特化该模板，让 `registration::type_<T>("name").capability<Capability>()`
 * 自动注册对应 `ops`。
 */
template <typename Capability, typename T> struct capability_model {};

namespace proxy {

template <typename Dispatch, typename Signature> struct convention {
  using dispatch_type = Dispatch;
  using signature_type = Signature;
};

template <typename Dispatch, typename Signature> struct type_convention {
  using dispatch_type = Dispatch;
  using signature_type = Signature;
};

template <auto Function> struct free_function_dispatch {
  template <typename T> static constexpr auto member = Function;
};

template <typename Signature> struct convention_slot;

template <typename R, typename... Args> struct convention_slot<R(Args...)> {
  using const_function_type = R (*)(const void*, Args...);
  using mutable_function_type = R (*)(void*, Args...);

  const_function_type const_call = nullptr;
  mutable_function_type mutable_call = nullptr;

  [[nodiscard]] bool valid() const noexcept {
    return const_call != nullptr || mutable_call != nullptr;
  }
};

template <typename R, typename... Args> struct convention_slot<R(Args...) noexcept> {
  using const_function_type = R (*)(const void*, Args...) noexcept;
  using mutable_function_type = R (*)(void*, Args...) noexcept;

  const_function_type const_call = nullptr;
  mutable_function_type mutable_call = nullptr;

  [[nodiscard]] bool valid() const noexcept {
    return const_call != nullptr || mutable_call != nullptr;
  }
};

template <typename Signature> struct type_convention_slot;

template <typename R, typename... Args> struct type_convention_slot<R(Args...)> {
  using function_type = R (*)(Args...);

  function_type call = nullptr;

  [[nodiscard]] bool valid() const noexcept { return call != nullptr; }
};

template <typename R, typename... Args> struct type_convention_slot<R(Args...) noexcept> {
  using function_type = R (*)(Args...) noexcept;

  function_type call = nullptr;

  [[nodiscard]] bool valid() const noexcept { return call != nullptr; }
};

template <std::size_t Index, typename Dispatch, typename Signature> struct indexed_convention {
  static constexpr std::size_t index = Index;
  static constexpr bool is_noexcept = false;
  using dispatch_type = Dispatch;
  using signature_type = Signature;
};

template <std::size_t Index, typename Dispatch, typename R, typename... Args>
struct indexed_convention<Index, Dispatch, R(Args...) noexcept> {
  static constexpr std::size_t index = Index;
  static constexpr bool is_noexcept = true;
  using dispatch_type = Dispatch;
  using signature_type = R(Args...) noexcept;
};

template <std::size_t Index, typename Dispatch, typename Signature> struct indexed_type_convention {
  static constexpr std::size_t index = Index;
  static constexpr bool is_noexcept = false;
  using dispatch_type = Dispatch;
  using signature_type = Signature;
};

template <std::size_t Index, typename Dispatch, typename R, typename... Args>
struct indexed_type_convention<Index, Dispatch, R(Args...) noexcept> {
  static constexpr std::size_t index = Index;
  static constexpr bool is_noexcept = true;
  using dispatch_type = Dispatch;
  using signature_type = R(Args...) noexcept;
};

template <typename IndexedConvention> struct convention_slot_for;

template <std::size_t Index, typename Dispatch, typename Signature>
struct convention_slot_for<indexed_convention<Index, Dispatch, Signature>> {
  using type = convention_slot<Signature>;
};

template <std::size_t Index, typename Dispatch, typename Signature>
struct convention_slot_for<indexed_type_convention<Index, Dispatch, Signature>> {
  using type = type_convention_slot<Signature>;
};

template <typename... Conventions> class convention_ops {
public:
  using storage_type = std::tuple<typename convention_slot_for<Conventions>::type...>;

  template <std::size_t Index> using slot_type = std::tuple_element_t<Index, storage_type>;

  [[nodiscard]] bool valid() const noexcept {
    return std::apply([](const auto&... slots) { return (slots.valid() && ...); }, slots_);
  }

  template <std::size_t Index> [[nodiscard]] const auto& get() const noexcept {
    return std::get<Index>(slots_);
  }

  template <std::size_t Index> [[nodiscard]] auto& get() noexcept {
    return std::get<Index>(slots_);
  }

private:
  storage_type slots_{};
};

template <typename MemberPointer> struct member_function_pointer_traits;

template <typename Class, typename R, typename... Args>
struct member_function_pointer_traits<R (Class::*)(Args...)> {
  static constexpr bool is_const = false;
  static constexpr bool is_noexcept = false;
};

template <typename Class, typename R, typename... Args>
struct member_function_pointer_traits<R (Class::*)(Args...) const> {
  static constexpr bool is_const = true;
  static constexpr bool is_noexcept = false;
};

template <typename Class, typename R, typename... Args>
struct member_function_pointer_traits<R (Class::*)(Args...) noexcept> {
  static constexpr bool is_const = false;
  static constexpr bool is_noexcept = true;
};

template <typename Class, typename R, typename... Args>
struct member_function_pointer_traits<R (Class::*)(Args...) const noexcept> {
  static constexpr bool is_const = true;
  static constexpr bool is_noexcept = true;
};

template <typename IndexedConvention, typename T> struct convention_callback;
template <typename IndexedConvention, typename T> struct type_convention_callback;

template <std::size_t Index, typename Dispatch, typename R, typename... Args, typename T>
struct convention_callback<indexed_convention<Index, Dispatch, R(Args...)>, T> {
  using value_type = std::remove_cv_t<std::remove_reference_t<T>>;
  static constexpr auto member = Dispatch::template member<value_type>;
  using member_traits = member_function_pointer_traits<std::remove_cv_t<decltype(member)>>;

  static_assert(std::is_member_function_pointer_v<decltype(member)>,
                "proxy convention dispatch requires a member function pointer");

  [[nodiscard]] static R call_const(const void* object, Args... args) {
    if constexpr (std::is_void_v<R>) {
      if (object != nullptr) {
        (static_cast<const value_type*>(object)->*member)(std::forward<Args>(args)...);
      }
    } else {
      if (object == nullptr) {
        return R{};
      }
      return (static_cast<const value_type*>(object)->*member)(std::forward<Args>(args)...);
    }
  }

  static R call_mutable(void* object, Args... args) {
    if constexpr (std::is_void_v<R>) {
      if (object != nullptr) {
        (static_cast<value_type*>(object)->*member)(std::forward<Args>(args)...);
      }
    } else {
      if (object == nullptr) {
        return R{};
      }
      return (static_cast<value_type*>(object)->*member)(std::forward<Args>(args)...);
    }
  }

  template <typename Slot> static void apply(Slot& slot) {
    if constexpr (member_traits::is_const) {
      slot.const_call = &call_const;
    } else {
      slot.mutable_call = &call_mutable;
    }
  }
};

template <std::size_t Index, typename Dispatch, typename R, typename... Args, typename T>
struct convention_callback<indexed_convention<Index, Dispatch, R(Args...) noexcept>, T> {
  using value_type = std::remove_cv_t<std::remove_reference_t<T>>;
  static constexpr auto member = Dispatch::template member<value_type>;
  using member_traits = member_function_pointer_traits<std::remove_cv_t<decltype(member)>>;

  static_assert(std::is_member_function_pointer_v<decltype(member)>,
                "proxy convention dispatch requires a member function pointer");
  static_assert(member_traits::is_noexcept,
                "noexcept proxy convention requires a noexcept member function");

  [[nodiscard]] static R call_const(const void* object, Args... args) noexcept {
    if constexpr (std::is_void_v<R>) {
      if (object != nullptr) {
        (static_cast<const value_type*>(object)->*member)(std::forward<Args>(args)...);
      }
    } else {
      if (object == nullptr) {
        return R{};
      }
      return (static_cast<const value_type*>(object)->*member)(std::forward<Args>(args)...);
    }
  }

  static R call_mutable(void* object, Args... args) noexcept {
    if constexpr (std::is_void_v<R>) {
      if (object != nullptr) {
        (static_cast<value_type*>(object)->*member)(std::forward<Args>(args)...);
      }
    } else {
      if (object == nullptr) {
        return R{};
      }
      return (static_cast<value_type*>(object)->*member)(std::forward<Args>(args)...);
    }
  }

  template <typename Slot> static void apply(Slot& slot) {
    if constexpr (member_traits::is_const) {
      slot.const_call = &call_const;
    } else {
      slot.mutable_call = &call_mutable;
    }
  }
};

template <std::size_t Index, typename Dispatch, typename R, typename... Args, typename T>
struct type_convention_callback<indexed_type_convention<Index, Dispatch, R(Args...)>, T> {
  using value_type = std::remove_cv_t<std::remove_reference_t<T>>;
  using function_type = R (*)(Args...);

  static constexpr auto member = Dispatch::template member<value_type>;

  static_assert(std::is_convertible_v<std::remove_cv_t<decltype(member)>, function_type>,
                "proxy type convention dispatch requires a static function with a matching "
                "signature");

  template <typename Slot> static void apply(Slot& slot) { slot.call = member; }
};

template <std::size_t Index, typename Dispatch, typename R, typename... Args, typename T>
struct type_convention_callback<indexed_type_convention<Index, Dispatch, R(Args...) noexcept>, T> {
  using value_type = std::remove_cv_t<std::remove_reference_t<T>>;
  using function_type = R (*)(Args...) noexcept;

  static constexpr auto member = Dispatch::template member<value_type>;

  static_assert(std::is_convertible_v<std::remove_cv_t<decltype(member)>, function_type>,
                "noexcept proxy type convention requires a noexcept static function with a "
                "matching signature");

  template <typename Slot> static void apply(Slot& slot) { slot.call = member; }
};

template <typename IndexedConvention> struct is_indexed_type_convention : std::false_type {};

template <std::size_t Index, typename Dispatch, typename Signature>
struct is_indexed_type_convention<indexed_type_convention<Index, Dispatch, Signature>>
    : std::true_type {};

template <typename T, typename Ops, typename IndexedConvention> void apply_convention(Ops& ops) {
  if constexpr (is_indexed_type_convention<IndexedConvention>::value) {
    type_convention_callback<IndexedConvention, T>::apply(
        ops.template get<IndexedConvention::index>());
  } else {
    convention_callback<IndexedConvention, T>::apply(ops.template get<IndexedConvention::index>());
  }
}

template <typename T, typename Ops, typename... IndexedConventions>
void apply_conventions(Ops& ops) {
  (apply_convention<T, Ops, IndexedConventions>(ops), ...);
}

template <typename IndexedConvention, typename View> struct view_mixin_for {};

template <std::size_t Index, typename Dispatch, typename Signature, typename View>
struct view_mixin_for<indexed_convention<Index, Dispatch, Signature>, View>
    : Dispatch::template view_mixin<indexed_convention<Index, Dispatch, Signature>, View> {};

template <typename... I> class convention_capability;

/** @brief 绑定到宿主的 Proxy 视图。宿主必须活过视图，模块失效后跳过调用。 */
template <cap::access A, typename Ops, typename... IndexedConventions>
class basic_convention_view
    : public view_mixin_for<IndexedConventions,
                            basic_convention_view<A, Ops, IndexedConventions...>>... {
public:
  using ops_type = Ops;
  basic_convention_view() noexcept = default;
  basic_convention_view(
      any_ref host,
      const cap::capability_binding<convention_capability<IndexedConventions...>>* binding) noexcept
      : basic_convention_view(host.get_type(), binding ? &binding->ops : nullptr, host) {}
  basic_convention_view(meta::type owner, const Ops* ops, any_ref source) noexcept {
    if (owner.same_context_type(source.get_type())) {
      host_ = A == cap::access::read_only
                  ? meta::detail::any_ref_access::read_only(source.as_const())
                  : source;
      ops_ = ops;
    }
  }
  [[nodiscard]] bool valid() const noexcept {
    const meta::detail::layer_call_guard guard{host_.get_type()};
    return guard && host_ && ops_ && ops_->valid();
  }
  explicit operator bool() const noexcept { return valid(); }
  [[nodiscard]] meta::type get_type() const noexcept {
    return valid() ? host_.get_type() : meta::type{};
  }
  [[nodiscard]] bool writable() const noexcept { return valid() && host_.writable(); }

  template <typename Convention, typename R, typename... Args>
  R invoke(Args&&... args) const noexcept(Convention::is_noexcept) {
    const meta::detail::layer_call_guard guard{host_.get_type()};
    const Ops* ops = guard && host_ ? ops_ : nullptr;
    if (ops && ops->valid()) {
      const auto& slot = ops->template get<Convention::index>();
      if (slot.const_call != nullptr) {
        if constexpr (std::is_void_v<R>) {
          slot.const_call(host_.data(), std::forward<Args>(args)...);
        } else {
          return slot.const_call(host_.data(), std::forward<Args>(args)...);
        }
      } else if (slot.mutable_call != nullptr && host_.writable()) {
        if constexpr (std::is_void_v<R>) {
          slot.mutable_call(host_.mutable_data(), std::forward<Args>(args)...);
        } else {
          return slot.mutable_call(host_.mutable_data(), std::forward<Args>(args)...);
        }
      }
    }

    if constexpr (!std::is_void_v<R>) {
      return R{};
    }
  }

private:
  any_ref host_{};
  const Ops* ops_ = nullptr;
};

template <typename Ops, typename... I>
using convention_view = basic_convention_view<cap::access::read_write, Ops, I...>;

template <typename Dispatch, typename IndexedConvention, typename Facade, typename = void>
struct type_facade_mixin_selector {};

template <typename Dispatch, typename IndexedConvention, typename Facade>
struct type_facade_mixin_selector<
    Dispatch, IndexedConvention, Facade,
    std::void_t<typename Dispatch::template facade_mixin<IndexedConvention, Facade>>>
    : Dispatch::template facade_mixin<IndexedConvention, Facade> {};

template <typename IndexedConvention, typename Facade> struct type_facade_mixin_for {};

template <std::size_t Index, typename Dispatch, typename Signature, typename Facade>
struct type_facade_mixin_for<indexed_type_convention<Index, Dispatch, Signature>, Facade>
    : type_facade_mixin_selector<Dispatch, indexed_type_convention<Index, Dispatch, Signature>,
                                 Facade> {};

template <typename Capability, typename T> struct convention_model {
  using capability_type = std::remove_cv_t<std::remove_reference_t<Capability>>;
  using value_type = std::remove_cv_t<std::remove_reference_t<T>>;
  using ops_type = typename capability_type::ops_type;

  inline static const ops_type value = [] {
    ops_type ops{};
    capability_type::template apply_conventions<value_type>(ops);
    return ops;
  }();

  /** @brief 为独立注册代生成一份完整绑定。 */
  [[nodiscard]] static cap::capability_binding<Capability> make() { return {value, {}}; }
  [[nodiscard]] static const ops_type* get() noexcept { return value.valid() ? &value : nullptr; }
};

/** @brief Proxy 的类型级视图。冻结后的函数表由注册代或模块持有。 */
template <typename... I>
class convention_facade : public cap::type_capability_base<convention_capability<I...>>,
                          public type_facade_mixin_for<I, convention_facade<I...>>... {
public:
  using contract = convention_capability<I...>;
  using ops_type = convention_ops<I...>;
  using base_type = cap::type_capability_base<contract>;
  convention_facade() noexcept = default;
  convention_facade(meta::type owner, const cap::capability_binding<contract>* binding) noexcept
      : base_type(owner, binding) {}
  template <typename Convention, typename R, typename... Args>
  R invoke_type(Args&&... args) const noexcept(Convention::is_noexcept) {
    const meta::detail::layer_call_guard guard{this->owner_};
    const auto* ops = guard && this->owner_ ? operations() : nullptr;
    if (!ops || !ops->valid()) {
      if constexpr (!std::is_void_v<R>) {
        return R{};
      }
    } else {
      const auto& slot = ops->template get<Convention::index>();
      if (slot.call != nullptr) {
        if constexpr (std::is_void_v<R>) {
          slot.call(std::forward<Args>(args)...);
        } else {
          return slot.call(std::forward<Args>(args)...);
        }
      }
    }

    if constexpr (!std::is_void_v<R>) {
      return R{};
    }
  }

protected:
  const ops_type* operations() const noexcept {
    return this->binding_ ? &this->binding_->ops : legacy_ops_;
  }
  // 仅旧 get_capability 的手工 raw ops 注册使用此后备入口。
  const ops_type* legacy_ops_ = nullptr;
};

template <typename... I> class convention_capability final : public convention_facade<I...> {
public:
  using facade_type = convention_facade<I...>;
  using ops_type = convention_ops<I...>;
  template <cap::access A> using view_type = basic_convention_view<A, ops_type, I...>;
  template <typename T> struct model : convention_model<convention_capability, T> {};
  template <typename T> static void apply_conventions(ops_type& ops) {
    proxy::apply_conventions<T, ops_type, I...>(ops);
  }
  static bool validate(const cap::capability_binding<convention_capability>& binding) noexcept {
    return binding.ops.valid();
  }

  convention_capability() = default;
  explicit convention_capability(meta::type type) noexcept {
    this->owner_ = type;
    this->binding_ = meta::detail::selected_binding<convention_capability>(type);
    if (!this->binding_ && type)
      this->legacy_ops_ = static_cast<const ops_type*>(
          meta::detail::find_type_capability(type, capability_key_of<ops_type>()));
  }
  [[nodiscard]] bool valid() const noexcept {
    const meta::detail::layer_call_guard guard{this->owner_};
    const auto* ops = guard && this->owner_ ? this->operations() : nullptr;
    return ops && ops->valid();
  }
  explicit operator bool() const noexcept { return valid(); }
  [[nodiscard]] meta::type get_type() const noexcept {
    return valid() ? this->owner_ : meta::type{};
  }
  /** @brief 旧查询保留宿主的动态读写权限。 */
  [[nodiscard]] convention_view<ops_type, I...> bind(any_ref host) const noexcept {
    const meta::detail::layer_call_guard guard{this->owner_};
    if (!guard || !this->owner_)
      return {};
    return {this->owner_, this->operations(), host};
  }
};

template <typename... Conventions> struct capability_builder_state;

template <std::size_t Index, typename Convention> struct index_convention;

template <std::size_t Index, typename Dispatch, typename Signature>
struct index_convention<Index, convention<Dispatch, Signature>> {
  using type = indexed_convention<Index, Dispatch, Signature>;
};

template <std::size_t Index, typename Dispatch, typename Signature>
struct index_convention<Index, type_convention<Dispatch, Signature>> {
  using type = indexed_type_convention<Index, Dispatch, Signature>;
};

template <typename Sequence, typename... Conventions> struct build_convention_capability;

template <std::size_t... Indexes, typename... Conventions>
struct build_convention_capability<std::index_sequence<Indexes...>, Conventions...> {
  using type = convention_capability<typename index_convention<Indexes, Conventions>::type...>;
};

template <typename... Conventions> struct capability_builder_state {
  template <typename Dispatch, typename Signature>
  using add_convention = capability_builder_state<Conventions..., convention<Dispatch, Signature>>;

  template <typename Dispatch, typename Signature>
  using add_type_convention =
      capability_builder_state<Conventions..., type_convention<Dispatch, Signature>>;

  using build =
      typename build_convention_capability<std::make_index_sequence<sizeof...(Conventions)>,
                                           Conventions...>::type;
};

} // namespace proxy

// 旧查询从同一份协议绑定取得函数表，也接受仅以 ops key 登记的历史扩展。
template <typename... I> struct type_capability_traits<proxy::convention_ops<I...>> {
  using ops_type = proxy::convention_ops<I...>;
  using result_type = const ops_type*;
  static result_type get_raw(const type& owner) noexcept {
    if (!owner)
      return nullptr;
    if (auto* binding = detail::selected_binding<proxy::convention_capability<I...>>(owner))
      return &binding->ops;
    return static_cast<result_type>(
        detail::find_type_capability(owner, capability_key_of<ops_type>()));
  }
  static result_type get(const type& owner) noexcept { return get_raw(owner); }
  static bool has(const type& owner) noexcept { return get_raw(owner) != nullptr; }
};

template <typename... I> struct type_capability_traits<proxy::convention_capability<I...>> {
  using result_type = proxy::convention_capability<I...>;
  static result_type get(const type& owner) noexcept { return result_type{owner}; }
  static auto get_raw(const type& owner) noexcept {
    return owner.template get_raw_ops<typename result_type::ops_type>();
  }
  static bool has(const type& owner) noexcept { return get(owner).valid(); }
};
template <typename... I> struct capability_view_traits<proxy::convention_capability<I...>> {
  using contract = proxy::convention_capability<I...>;
  using result_type = proxy::convention_view<typename contract::ops_type, I...>;
  static constexpr bool supported = true;
  static result_type bind(any_ref host) { return contract{host.get_type()}.bind(host); }
};

/**
 * @brief Proxy 风格 capability 构建器。
 *
 * `add_convention<Dispatch, Signature>` 增加一个成员访问约定，`build` 生成可直接用于
 * `registration::type_<T>("name").capability<Capability>()` 和
 * `any_ref::get_capability<Capability>()` 的 capability 类型。
 */
class capability_builder {
public:
  template <typename Dispatch, typename Signature>
  using add_convention = proxy::capability_builder_state<proxy::convention<Dispatch, Signature>>;

  template <typename Dispatch, typename Signature>
  using add_type_convention =
      proxy::capability_builder_state<proxy::type_convention<Dispatch, Signature>>;
};

namespace detail {

template <typename Capability, typename T, typename = void>
struct has_capability_model : std::false_type {};

template <typename Capability, typename T>
struct has_capability_model<
    Capability, T,
    std::void_t<typename capability_model<std::remove_cv_t<std::remove_reference_t<Capability>>,
                                          std::remove_cv_t<std::remove_reference_t<T>>>::ops_type,
                decltype(capability_model<std::remove_cv_t<std::remove_reference_t<Capability>>,
                                          std::remove_cv_t<std::remove_reference_t<T>>>::get())>> {
  using capability_type = std::remove_cv_t<std::remove_reference_t<Capability>>;
  using value_type = std::remove_cv_t<std::remove_reference_t<T>>;
  using model_type = capability_model<capability_type, value_type>;
  using ops_type = typename model_type::ops_type;

  static constexpr bool value = std::is_same_v<ops_type, typename capability_type::ops_type> &&
                                std::is_convertible_v<decltype(model_type::get()), const ops_type*>;
};

template <typename Capability, typename T>
inline constexpr bool has_capability_model_v = has_capability_model<Capability, T>::value;

template <typename Capability, typename T, typename = void>
struct has_capability_auto_model : std::false_type {};

template <typename Capability, typename T>
struct has_capability_auto_model<
    Capability, T,
    std::void_t<typename std::remove_cv_t<std::remove_reference_t<Capability>>::template model<
                    std::remove_cv_t<std::remove_reference_t<T>>>::ops_type,
                decltype(std::remove_cv_t<std::remove_reference_t<Capability>>::template model<
                         std::remove_cv_t<std::remove_reference_t<T>>>::get())>> {
  using capability_type = std::remove_cv_t<std::remove_reference_t<Capability>>;
  using value_type = std::remove_cv_t<std::remove_reference_t<T>>;
  using model_type = typename capability_type::template model<value_type>;
  using ops_type = typename model_type::ops_type;

  static constexpr bool value = std::is_same_v<ops_type, typename capability_type::ops_type> &&
                                std::is_convertible_v<decltype(model_type::get()), const ops_type*>;
};

template <typename Capability, typename T>
inline constexpr bool has_capability_auto_model_v = has_capability_auto_model<Capability, T>::value;

template <typename C> inline constexpr bool is_proxy_capability = false;
template <typename... I>
inline constexpr bool is_proxy_capability<proxy::convention_capability<I...>> = true;

// 两个旧注册 builder 共享相同的模型优先级，Proxy 按协议键发布整份绑定。
template <typename C, typename T, typename Pending>
error add_inferred_capability(Pending& pending) {
  if constexpr (has_capability_model_v<C, T> || has_capability_auto_model_v<C, T>) {
    const typename C::ops_type* ops = [] {
      if constexpr (has_capability_model_v<C, T>)
        return capability_model<C, T>::get();
      else
        return C::template model<T>::get();
    }();
    if (!ops)
      return registration_errc::unsupported;
    if constexpr (is_proxy_capability<C>) {
      cap::capability_binding<C> binding{*ops, {}};
      if (!C::validate(binding))
        return registration_errc::unsupported;
      return pending.add_owned_capability(
          cap::contract_id<C>(), make_owned_capability(std::move(binding), pending.resource()));
    } else {
      return pending.add_capability(capability_key_of<typename C::ops_type>(), ops);
    }
  } else {
    const C* data = capabilities::get<C, T>();
    return data ? pending.add_capability(capability_key_of<C>(), data)
                : error{registration_errc::unsupported};
  }
}

} // namespace detail

} // namespace caors::meta

#define CAORS_META_DEF_MEM_DISPATCH(dispatch_name, member_name)                                    \
  struct dispatch_name {                                                                           \
    template <typename T>                                                                          \
    static constexpr auto member = &std::remove_cv_t<std::remove_reference_t<T>>::member_name;     \
                                                                                                   \
    template <typename Convention, typename View> struct view_mixin;                               \
                                                                                                   \
    template <std::size_t Index, typename R, typename... Args, typename View>                      \
    struct view_mixin<caors::meta::proxy::indexed_convention<Index, dispatch_name, R(Args...)>,    \
                      View> {                                                                      \
      R member_name(Args... args) const {                                                          \
        return static_cast<const View*>(this)                                                      \
            ->template invoke<                                                                     \
                caors::meta::proxy::indexed_convention<Index, dispatch_name, R(Args...)>, R>(      \
                std::forward<Args>(args)...);                                                      \
      }                                                                                            \
    };                                                                                             \
                                                                                                   \
    template <std::size_t Index, typename R, typename... Args, typename View>                      \
    struct view_mixin<                                                                             \
        caors::meta::proxy::indexed_convention<Index, dispatch_name, R(Args...) noexcept>, View> { \
      R member_name(Args... args) const noexcept {                                                 \
        return static_cast<const View*>(this)                                                      \
            ->template invoke<                                                                     \
                caors::meta::proxy::indexed_convention<Index, dispatch_name, R(Args...) noexcept>, \
                R>(std::forward<Args>(args)...);                                                   \
      }                                                                                            \
    };                                                                                             \
  }

#define CAORS_META_DEF_TYPE_DISPATCH(dispatch_name, member_name)                                   \
  struct dispatch_name {                                                                           \
    template <typename T>                                                                          \
    static constexpr auto member = &std::remove_cv_t<std::remove_reference_t<T>>::member_name;     \
                                                                                                   \
    template <typename Convention, typename Facade> struct facade_mixin;                           \
                                                                                                   \
    template <std::size_t Index, typename R, typename... Args, typename Facade>                    \
    struct facade_mixin<                                                                           \
        caors::meta::proxy::indexed_type_convention<Index, dispatch_name, R(Args...)>, Facade> {   \
      R member_name(Args... args) const {                                                          \
        return static_cast<const Facade*>(this)                                                    \
            ->template invoke_type<                                                                \
                caors::meta::proxy::indexed_type_convention<Index, dispatch_name, R(Args...)>, R>( \
                std::forward<Args>(args)...);                                                      \
      }                                                                                            \
    };                                                                                             \
                                                                                                   \
    template <std::size_t Index, typename R, typename... Args, typename Facade>                    \
    struct facade_mixin<                                                                           \
        caors::meta::proxy::indexed_type_convention<Index, dispatch_name, R(Args...) noexcept>,    \
        Facade> {                                                                                  \
      R member_name(Args... args) const noexcept {                                                 \
        return static_cast<const Facade*>(this)                                                    \
            ->template invoke_type<caors::meta::proxy::indexed_type_convention<                    \
                                       Index, dispatch_name, R(Args...) noexcept>,                 \
                                   R>(std::forward<Args>(args)...);                                \
      }                                                                                            \
    };                                                                                             \
  }

#define CAORS_META_DEF_FREE_TYPE_DISPATCH(dispatch_name, member_name, function_value)              \
  struct dispatch_name {                                                                           \
    template <typename T> static constexpr auto member = function_value;                           \
                                                                                                   \
    template <typename Convention, typename Facade> struct facade_mixin;                           \
                                                                                                   \
    template <std::size_t Index, typename R, typename... Args, typename Facade>                    \
    struct facade_mixin<                                                                           \
        caors::meta::proxy::indexed_type_convention<Index, dispatch_name, R(Args...)>, Facade> {   \
      R member_name(Args... args) const {                                                          \
        return static_cast<const Facade*>(this)                                                    \
            ->template invoke_type<                                                                \
                caors::meta::proxy::indexed_type_convention<Index, dispatch_name, R(Args...)>, R>( \
                std::forward<Args>(args)...);                                                      \
      }                                                                                            \
    };                                                                                             \
                                                                                                   \
    template <std::size_t Index, typename R, typename... Args, typename Facade>                    \
    struct facade_mixin<                                                                           \
        caors::meta::proxy::indexed_type_convention<Index, dispatch_name, R(Args...) noexcept>,    \
        Facade> {                                                                                  \
      R member_name(Args... args) const noexcept {                                                 \
        return static_cast<const Facade*>(this)                                                    \
            ->template invoke_type<caors::meta::proxy::indexed_type_convention<                    \
                                       Index, dispatch_name, R(Args...) noexcept>,                 \
                                   R>(std::forward<Args>(args)...);                                \
      }                                                                                            \
    };                                                                                             \
  }

#endif
