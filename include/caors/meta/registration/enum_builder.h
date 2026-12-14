// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/registration/detail/binding.h"
#include "caors/meta/detail/type/descriptor_model.h"
#include "caors/meta/error.h"
#include "caors/meta/resolve.h"
#include "caors/meta/registration/enumeration.h"
#include "caors/meta/registry.h"

#include <cstdint>
#include <string_view>
#include <type_traits>
#include <utility>

namespace caors::meta::registration {

template <typename T> class enum_builder;
template <typename T> class enum_value_bind;

/** @brief 枚举项注册输入。 */
template <typename T> struct enum_value_entry {
  using enum_type = std::remove_cv_t<std::remove_reference_t<T>>;
  static_assert(std::is_enum_v<enum_type>, "registration::enum_value_entry requires an enum type");

  string_name name{};
  enum_type value{};
  error status{};
};

/** @brief 创建枚举项注册输入，用于 `registration::enum_<T>()(...)`。 */
template <typename Enum>
[[nodiscard]] enum_value_entry<Enum> value(string_name name, Enum enum_value) {
  using enum_type = std::remove_cv_t<std::remove_reference_t<Enum>>;
  static_assert(std::is_enum_v<enum_type>, "registration::value requires an enum type");
  return enum_value_entry<enum_type>{name, static_cast<enum_type>(enum_value)};
}

/** @brief 创建枚举项注册输入，用于 `registration::enum_<T>()(...)`。 */
template <typename Enum>
[[nodiscard]] enum_value_entry<Enum> value(std::string_view name, Enum enum_value) {
  enum_value_entry<Enum> entry{{}, enum_value};
  entry.name = string_name::try_intern(name, entry.status);
  return entry;
}

/** @brief 枚举类型注册构建器，提交前在 pending record 中收集枚举项和 metadata。 */
template <typename T> class enum_builder {
  static_assert(std::is_enum_v<std::remove_cv_t<std::remove_reference_t<T>>>,
                "T must be an enum type");

public:
  using value_type = std::remove_cv_t<std::remove_reference_t<T>>;

  enum_builder(meta::registry& registry, std::string_view name)
      : registry_(&registry),
        pending_(type_id_of<value_type>(), string_name::try_intern(name, status_)) {
    if (name.empty()) {
      status_ = {meta::registration_errc::invalid_argument};
    }
  }

  /** @brief 设置枚举类型稳定 GUID。 */
  enum_builder& guid(caors::guid guid_value) {
    pending_.guid = guid_value;
    return *this;
  }

  /** @brief 按协议标识发布完整绑定，供类型和宿主查询。 */
  template <typename C>
    requires meta::cap::contract<C>
  enum_builder& capability(meta::cap::binding<C> binding) {
    if (status_.ok())
      status_ = detail::add_binding(pending_, std::move(binding));
    return *this;
  }

  /** @brief 注册枚举项。重复名称返回
   * `meta::registration_errc::duplicate_name`，重复数值允许作为别名。 */
  enum_value_bind<T> value(std::string_view name, T enum_value);

  /** @brief 注册枚举项。重复名称返回
   * `meta::registration_errc::duplicate_name`，重复数值允许作为别名。 */
  enum_value_bind<T> value(string_name name, T enum_value);

  /** @brief 登记枚举类型注解，同类型重复登记时保留第一个错误。 */
  template <typename M> enum_builder& metadata(M&& entry) {
    if (status_.ok())
      status_ =
          meta::detail::emplace_type_metadata<T, M>(pending_.annotations(), std::forward<M>(entry));
    return *this;
  }

  /** @brief 用批量注册输入追加枚举项。 */
  template <typename... Entries> enum_builder& operator()(Entries&&... entries) {
    static_assert(
        (std::is_same_v<std::remove_cvref_t<Entries>, enum_value_entry<value_type>> && ...),
        "registration::enum_builder::operator() expects registration::value(...) entries");
    (apply_enum_value_entry(std::forward<Entries>(entries)), ...);
    return *this;
  }

  /** @brief 提交 pending 枚举类型数据；已注册枚举不会被继续修改。 */
  [[nodiscard]] error commit() {
    status_ = prepare_for_commit();
    if (status_.failed()) {
      return status_;
    }

    status_ = detail::add_binding(pending_, std::move(values_));
    if (status_.failed())
      return status_;
    status_ = registry_->commit_type(std::move(pending_));
    if (status_.ok()) {
      committed_type_ = registry_->template find_type<value_type>();
    }
    return status_;
  }

  /** @brief 校验 pending 枚举类型数据和 registry 冲突，不发布类型记录。 */
  [[nodiscard]] error validate() {
    status_ = prepare_for_commit();
    if (status_.failed()) {
      return status_;
    }

    status_ = registry_->validate_type(pending_);
    return status_;
  }

  [[nodiscard]] meta::type get() const noexcept {
    return committed_type_ ? committed_type_
                           : (registry_ != nullptr ? registry_->template find_type<value_type>()
                                                   : meta::type{});
  }

  [[nodiscard]] error result() const noexcept { return status_; }
  [[nodiscard]] bool succeeded() const noexcept { return status_.ok(); }

private:
  friend class enum_value_bind<T>;

  enum_builder& apply_enum_value_entry(const enum_value_entry<value_type>& entry) {
    if (status_.ok())
      status_ = entry.status;
    return add_enum_value(entry.name, entry.value);
  }

  template <typename M> void apply_enum_value_metadata(std::size_t index, M&& entry) {
    if (status_.failed())
      return;
    if (index >= values_.data.entries.size()) {
      status_ = meta::registration_errc::invalid_argument;
      return;
    }
    status_ = enum_registration::annotate(values_, index, std::forward<M>(entry));
  }

  enum_builder& add_enum_value(string_name name, T value) {
    if (status_.ok())
      status_ = enum_registration::add(values_, name, value);
    return *this;
  }

  [[nodiscard]] error prepare_for_commit() {
    if (status_.failed()) {
      return status_;
    }

    if (!meta::cap::enumeration::validate(values_))
      return meta::registration_errc::invalid_argument;

    const meta::detail::type_descriptor* fallback =
        meta::detail::type_descriptor_of<value_type>();
    if (!fallback) {
      return {meta::registration_errc::invalid_type};
    }

    return pending_.set_static_data(fallback);
  }

  error status_{};
  meta::registry* registry_ = nullptr;
  meta::detail::type_data pending_{};
  using enum_registration = meta::detail::enumeration_registration<value_type>;
  meta::cap::binding<meta::cap::enumeration> values_ = enum_registration::make();
  meta::type committed_type_{};
};

/** @brief 刚注册枚举项的绑定对象，用于追加枚举项 metadata。 */
template <typename T> class enum_value_bind final {
public:
  enum_value_bind(enum_builder<T>& builder, std::size_t index) noexcept
      : builder_(&builder), index_(index) {}

  template <typename... Entries> enum_builder<T>& operator()(Entries&&... entries) {
    (builder_->apply_enum_value_metadata(index_, std::forward<Entries>(entries)), ...);
    return *builder_;
  }

  enum_value_bind<T> value(std::string_view name, T enum_value) {
    return builder_->value(name, enum_value);
  }

  enum_value_bind<T> value(string_name name, T enum_value) {
    return builder_->value(name, enum_value);
  }

  enum_builder<T>& guid(caors::guid guid_value) { return builder_->guid(guid_value); }

  template <meta::cap::contract C> enum_builder<T>& capability(meta::cap::binding<C> binding) {
    return builder_->template capability<C>(std::move(binding));
  }

  template <typename M> enum_builder<T>& metadata(M&& entry) {
    return builder_->metadata(std::forward<M>(entry));
  }

  [[nodiscard]] error commit() { return builder_->commit(); }
  [[nodiscard]] error validate() { return builder_->validate(); }
  [[nodiscard]] meta::type get() const noexcept { return builder_->get(); }
  [[nodiscard]] error result() const noexcept { return builder_->result(); }
  [[nodiscard]] bool succeeded() const noexcept { return builder_->succeeded(); }
  [[nodiscard]] operator enum_builder<T>&() noexcept { return *builder_; }
  [[nodiscard]] operator const enum_builder<T>&() const noexcept { return *builder_; }

private:
  enum_builder<T>* builder_ = nullptr;
  std::size_t index_;
};

template <typename T>
enum_value_bind<T> enum_builder<T>::value(std::string_view name, T enum_value) {
  return value(string_name::try_intern(name, status_), enum_value);
}

template <typename T> enum_value_bind<T> enum_builder<T>::value(string_name name, T enum_value) {
  const auto index = values_.data.entries.size();
  add_enum_value(name, enum_value);
  return enum_value_bind<T>{*this, index};
}

/** @brief 在指定注册表中创建枚举类型注册构建器。 */
template <typename T>
[[nodiscard]] enum_builder<T> enum_(meta::registry& registry, std::string_view name) {
  return enum_builder<T>{registry, name};
}

} // namespace caors::meta::registration
