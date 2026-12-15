// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/cap/binding.h"
#include "caors/meta/error.h"

#include <cstddef>
#include <string_view>
#include <utility>

namespace caors::meta::detail {

enum class proxy_target { property, method, construction, enum_value };

/** @brief 借用类型候选和声明下标。可在追加其他声明后使用，所属构建器须存活。 */
template <typename Owner, proxy_target Target, typename Index = std::size_t>
class registration_proxy {
  friend Owner;
  registration_proxy(Owner& owner, Index index) noexcept : owner_(owner), index_(index) {}

public:
  /** @brief 将注解写到创建此代理的声明。出错后，整份候选保留首个错误。 */
  template <typename... M> Owner& operator()(M&&... annotations) const {
    if (!owner_.can_edit())
      return owner_;
    if constexpr (sizeof...(M) > 0) {
      // 构造用户注解或分配空间可能抛出；全部写完前禁止提交部分结果。
      owner_.status_ = registration_errc::invalid_argument;
      error status;
      auto add = [&](auto&& item) {
        status = owner_.template apply_entry<Target>(index_, std::forward<decltype(item)>(item));
        return status.ok();
      };
      (void)(add(std::forward<M>(annotations)) && ...);
      owner_.status_ = status;
    }
    return owner_;
  }

  template <auto Member, auto Setter = nullptr, typename... M>
  decltype(auto) property(std::string_view name, M&&... annotations) const
    requires requires {
      std::declval<Owner&>().template property<Member, Setter>(name,
                                                               std::forward<M>(annotations)...);
    }
  {
    return owner_.template property<Member, Setter>(name, std::forward<M>(annotations)...);
  }
  template <auto Method, typename... M>
  decltype(auto) method(std::string_view name, M&&... annotations) const
    requires requires {
      std::declval<Owner&>().template method<Method>(name, std::forward<M>(annotations)...);
    }
  {
    return owner_.template method<Method>(name, std::forward<M>(annotations)...);
  }
  template <typename E, typename... M>
  decltype(auto) value(std::string_view name, E item, M&&... annotations) const
    requires requires { std::declval<Owner&>().value(name, item, std::forward<M>(annotations)...); }
  {
    return owner_.value(name, item, std::forward<M>(annotations)...);
  }
  template <typename M> Owner& metadata(M&& annotation) const {
    return owner_.metadata(std::forward<M>(annotation));
  }
  template <typename M, typename... Args> Owner& emplace_metadata(Args&&... args) const {
    return owner_.template emplace_metadata<M>(std::forward<Args>(args)...);
  }
  template <typename Base>
  Owner& polymorphic_as() const
    requires requires { std::declval<Owner&>().template polymorphic_as<Base>(); }
  {
    return owner_.template polymorphic_as<Base>();
  }
  template <typename C> Owner& capability(cap::binding<C> binding) const {
    return owner_.template capability<C>(std::move(binding));
  }
  template <typename C, typename... Traits> Owner& capability() const {
    return owner_.template capability<C, Traits...>();
  }
  template <typename... A, typename... M>
  decltype(auto) constructor(M&&... annotations) const
    requires requires {
      std::declval<Owner&>().template constructor<A...>(std::forward<M>(annotations)...);
    }
  {
    return owner_.template constructor<A...>(std::forward<M>(annotations)...);
  }
  template <auto Factory, typename... M>
  decltype(auto) factory(M&&... annotations) const
    requires requires {
      std::declval<Owner&>().template factory<Factory>(std::forward<M>(annotations)...);
    }
  {
    return owner_.template factory<Factory>(std::forward<M>(annotations)...);
  }
  [[nodiscard]] error commit() const { return owner_.commit(); }

private:
  Owner& owner_;
  Index index_;
};
} // namespace caors::meta::detail
