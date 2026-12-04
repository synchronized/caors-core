// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/config.h"
#include "caors/meta/build_diagnostic.h"
#include "caors/meta/cap/model.h"
#include "caors/meta/detail/type_record.h"
#include "caors/meta/property_constraints.h"

#include <memory>
#include <typeinfo>
#include <variant>

namespace caors::meta::detail {
struct extension_entry {
  string_name property{};
  std::variant<metadata_entry, cap::detail::capability_data> payload;
  [[nodiscard]] error apply(type_record& record, build_diagnostic& diagnostic);
  void undo(type_record& record) noexcept;
};

struct extension_batch {
  const native_type_descriptor& native;
  const std::type_info& cpp_type;
  string_name name;
  base::vector<extension_entry> entries;
};

struct extension_queue {
  base::vector<memory::unique_ptr<extension_batch>> batches;
};
} // namespace caors::meta::detail

namespace caors::meta {
/** @brief 为本代的类型和本地声明属性追加注解或能力。显式提交后在冻结时解析目标。 */
template <typename T> class extension_builder final {
public:
  /** @brief 原位构造类型注解，支持不可移动载荷。 */
  template <typename M, typename... A> extension_builder& emplace_metadata(A&&... args) {
    return annotate<M>({}, std::forward<A>(args)...);
  }
  /** @brief 登记一个类型注解，归一化后的原生类型是唯一键。 */
  template <typename M> extension_builder& metadata(M&& value) {
    return emplace_metadata<M>(std::forward<M>(value));
  }
  /** @brief 原位构造指定属性的注解，属性必须由 T 直接声明。 */
  template <typename M, typename... A>
  extension_builder& emplace_property_metadata(std::string_view property, A&&... args) {
    if (property.empty() && !status_)
      status_ = registration_errc::invalid_field;
    return annotate<M>(string_name{property}, std::forward<A>(args)...);
  }
  /** @brief 为指定属性追加注解。range 与属性声明使用相同的上下界键。 */
  template <typename M> extension_builder& property(std::string_view name, M&& value) {
    if constexpr (std::same_as<std::remove_cvref_t<M>, registration::property_range>) {
      if (!editable())
        return *this;
#if CAORS_HAS_EXCEPTIONS
      const auto count = batch_->entries.size();
      try {
#endif
        property(name, std::forward<M>(value).minimum);
        return property(name, std::forward<M>(value).maximum);
#if CAORS_HAS_EXCEPTIONS
      } catch (...) {
        while (batch_->entries.size() > count)
          batch_->entries.pop_back();
        throw;
      }
#endif
    } else {
      return emplace_property_metadata<M>(name, std::forward<M>(value));
    }
  }
  /** @brief 安装完整绑定，允许覆盖固有能力，同代显式绑定只能有一份。 */
  template <typename C> extension_builder& capability(cap::capability_binding<C> binding) {
    if (!editable())
      return *this;
    const auto key = cap::contract_id<C>();
    for (const auto& entry : batch_->entries) {
      const auto* prior = std::get_if<cap::detail::capability_data>(&entry.payload);
      if (prior && prior->key == key) {
        status_ = registration_errc::duplicate_component;
        return *this;
      }
    }
    if constexpr (requires { C::validate(binding); }) {
      if (!C::validate(binding)) {
        status_ = registration_errc::invalid_argument;
        return *this;
      }
    }
    auto owned = cap::detail::make_owned_capability(std::move(binding), resource_);
    batch_->entries.push_back(
        {{}, cap::detail::capability_data{key, owned->data(), std::move(owned)}});
    return *this;
  }
  /** @brief 由指定 Traits 或协议对 T 的默认 Traits 生成绑定。 */
  template <typename C, typename Traits = typename C::template traits_type<T>>
  extension_builder& capability() {
    if (!editable())
      return *this;
    return capability<C>(cap::capability_model<C, Traits>::make());
  }
  /** @brief 将整份扩展交给构建器，未提交的扩展随子构建器销毁。 */
  [[nodiscard]] error commit() {
    if (!editable())
      return status_;
    auto queue = queue_.lock();
    queue->batches.push_back(std::move(batch_));
    return {};
  }

private:
  friend class registry_builder;
  extension_builder(const std::shared_ptr<detail::extension_queue>& queue,
                    const detail::native_type_descriptor& native, string_name name,
                    memory_resource& resource)
      : queue_(queue), resource_(&resource),
        batch_(memory::make_unique<detail::extension_batch>(
            &resource, native, typeid(T), name,
            base::vector<detail::extension_entry>(
                0, base::allocator<detail::extension_entry>{resource}))) {}

  bool editable() {
    if (!status_ && (!batch_ || queue_.expired()))
      status_ = registration_errc::invalid_argument;
    return !status_;
  }
  template <typename M, typename... A>
  extension_builder& annotate(string_name property, A&&... args) {
    using U = std::remove_cvref_t<M>;
    if (!editable())
      return *this;
    const auto id = type_id_of<U>();
    for (const auto& entry : batch_->entries) {
      const auto* prior = std::get_if<detail::metadata_entry>(&entry.payload);
      if (entry.property == property && prior && prior->id == id) {
        status_ = registration_errc::duplicate_component;
        return *this;
      }
    }
    core::erased_storage payload{*resource_};
    payload.emplace<U>(std::forward<A>(args)...);
    batch_->entries.push_back({property, detail::metadata_entry{id, std::move(payload)}});
    return *this;
  }
  std::weak_ptr<detail::extension_queue> queue_;
  memory_resource* resource_;
  memory::unique_ptr<detail::extension_batch> batch_;
  error status_;
};
} // namespace caors::meta
