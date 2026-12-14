// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/error.h"
#include "caors/identity/type_id.h"
#include "caors/containers/string.h"
#include "caors/containers/vector.h"
#include "caors/identity/type_name.h"
#include "caors/memory/resource.h"
#include "caors/memory/default_resource.h"
#include "caors/memory/unique_ptr.h"
#include "caors/meta/error.h"
#include "caors/meta/registry.h"
#include "caors/meta/registration/enum_builder.h"
#include "caors/meta/registration/type_builder.h"

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace caors::meta::registration {

/** @brief 批量注册项类型。 */
enum class batch_item_kind {
  type,
  enumeration,
};

/** @brief 批量注册失败诊断。 */
struct batch_diagnostic {
  batch_item_kind kind = batch_item_kind::type;
  std::size_t index = static_cast<std::size_t>(-1);
  type_id id{};
  identity::string_name name{};
  error status{};
};

/** @brief 返回批量注册项类型的调试文本。 */
[[nodiscard]] inline std::string_view to_string(batch_item_kind kind) noexcept {
  switch (kind) {
  case batch_item_kind::type:
    return "type";
  case batch_item_kind::enumeration:
    return "enum";
  }

  return "unknown";
}

/**
 * @brief 按顺序提交多个 registration builder 的批量注册器。
 *
 * `commit()` 是顺序提交，遇到第一处失败时停止，不回滚之前已经成功发布的注册项。
 * 需要降低半成功概率时，可先调用 `validate_all()` 做预检；预检不会发布类型记录。
 */
class batch_builder final {
  class item_base;
  template <typename Builder> class item_model;

public:
  explicit batch_builder(meta::registry& registry) noexcept
      : registry_(&registry), resource_(registry.internal_resource()),
        items_(item_list::allocator_type{resource_}) {}

  batch_builder(const batch_builder&) = delete;
  batch_builder& operator=(const batch_builder&) = delete;
  batch_builder(batch_builder&&) noexcept = default;
  batch_builder& operator=(batch_builder&& other) noexcept {
    if (this != &other) {
      // 注册资源与其容器一起转移，保证后续写入使用同一资源。
      std::destroy_at(this);
      std::construct_at(this, std::move(other));
    }
    return *this;
  }

  /** @brief 追加普通类型注册项。 */
  template <typename T> type_builder<T>& type_(std::string_view name) {
    using value_type = std::remove_cv_t<std::remove_reference_t<T>>;
    auto builder = registration::type_<value_type>(*registry_, name);
    auto item = make_item<type_builder<value_type>>(
        batch_item_kind::type, type_id_of<value_type>(),
        identity::string_name::find(name).value_or(identity::string_name{}), std::move(builder));
    auto* model = static_cast<item_model<type_builder<value_type>>*>(item.get());
    type_builder<value_type>& result = model->builder;
    items_.push_back(std::move(item));
    return result;
  }

  /** @brief 追加使用类型身份名称的普通注册项。 */
  template <typename T>
  type_builder<T>& type_() {
    return type_<T>(identity::declared_type_name<T>());
  }

  /** @brief 追加枚举类型注册项。 */
  template <typename T> enum_builder<T>& enum_(std::string_view name) {
    using value_type = std::remove_cv_t<std::remove_reference_t<T>>;
    auto builder = registration::enum_<value_type>(*registry_, name);
    auto item = make_item<enum_builder<value_type>>(
        batch_item_kind::enumeration, type_id_of<value_type>(),
        identity::string_name::find(name).value_or(identity::string_name{}), std::move(builder));
    auto* model = static_cast<item_model<enum_builder<value_type>>*>(item.get());
    enum_builder<value_type>& result = model->builder;
    items_.push_back(std::move(item));
    return result;
  }

  /** @brief 顺序提交注册项，遇到第一处失败时停止。 */
  [[nodiscard]] error commit() {
    if (committed_) {
      return status_;
    }

    committed_ = true;
    failure_ = {};
    status_ = {};

    for (std::size_t index = 0; index < items_.size(); ++index) {
      item_base& item = *items_[index];
      const error item_status = item.commit();
      if (item_status.failed()) {
        status_ = item_status;
        failure_ = batch_diagnostic{item.kind(), index, item.id(), item.name(), item_status};
        return status_;
      }
    }

    return status_;
  }

  /** @brief 预检全部注册项和同一 batch 内的显式 ID/name 冲突，不发布任何记录。 */
  [[nodiscard]] error validate_all() {
    if (committed_) {
      return status_;
    }

    failure_ = {};
    status_ = {};
    containers::vector<type_id> seen_ids{containers::vector<type_id>::allocator_type{resource_}};
    containers::vector<identity::string_name> seen_names{
        containers::vector<identity::string_name>::allocator_type{resource_}};

    for (std::size_t index = 0; index < items_.size(); ++index) {
      item_base& item = *items_[index];
      const error duplicate_status = validate_unique_batch_identity(item, seen_ids, seen_names);
      if (duplicate_status.failed()) {
        status_ = duplicate_status;
        failure_ = batch_diagnostic{item.kind(), index, item.id(), item.name(), duplicate_status};
        return status_;
      }

      const error item_status = item.validate();
      if (item_status.failed()) {
        status_ = item_status;
        failure_ = batch_diagnostic{item.kind(), index, item.id(), item.name(), item_status};
        return status_;
      }

      seen_ids.push_back(item.id());
      if (item.name()) {
        seen_names.push_back(item.name());
      }
    }

    return status_;
  }

  [[nodiscard]] error result() const noexcept { return status_; }
  [[nodiscard]] bool succeeded() const noexcept { return status_.ok(); }
  [[nodiscard]] std::size_t size() const noexcept { return items_.size(); }
  [[nodiscard]] bool has_diagnostic() const noexcept { return failure_.status.failed(); }
  [[nodiscard]] const batch_diagnostic* diagnostic() const noexcept {
    return has_diagnostic() ? &failure_ : nullptr;
  }
  [[nodiscard]] batch_item_kind failed_kind() const noexcept { return failure_.kind; }
  [[nodiscard]] std::size_t failed_index() const noexcept { return failure_.index; }
  [[nodiscard]] type_id failed_type_id() const noexcept { return failure_.id; }
  [[nodiscard]] identity::string_name failed_name() const noexcept { return failure_.name; }

  /** @brief 返回首个失败项的可读诊断文本；没有失败时返回空字符串。 */
  [[nodiscard]] containers::string diagnostic_message() const {
    if (!has_diagnostic()) {
      return containers::make_string(resource_);
    }

    containers::string message = containers::make_string(resource_);
    message += "registration batch failed at item ";
    message += std::to_string(failure_.index).c_str();
    message += ": ";
    message += to_string(failure_.kind);
    if (failure_.name) {
      message += " ";
      message += failure_.name.view();
    }
    message += " ";
    message += failure_.status.code().message().c_str();
    return message;
  }

private:
  class item_base {
  public:
    virtual ~item_base() = default;

    [[nodiscard]] virtual error commit() = 0;
    [[nodiscard]] virtual error validate() = 0;
    [[nodiscard]] virtual batch_item_kind kind() const noexcept = 0;
    [[nodiscard]] virtual type_id id() const noexcept = 0;
    [[nodiscard]] virtual identity::string_name name() const noexcept = 0;
  };

  template <typename Builder> class item_model final : public item_base {
  public:
    item_model(batch_item_kind kind_value, type_id id_value, identity::string_name name_value,
               Builder&& builder_value)
        : builder(std::move(builder_value)), kind_(kind_value), id_(id_value), name_(name_value) {}

    [[nodiscard]] error commit() override { return builder.commit(); }
    [[nodiscard]] error validate() override { return builder.validate(); }
    [[nodiscard]] batch_item_kind kind() const noexcept override { return kind_; }
    [[nodiscard]] type_id id() const noexcept override { return id_; }
    [[nodiscard]] identity::string_name name() const noexcept override { return name_; }

    Builder builder;

  private:
    batch_item_kind kind_ = batch_item_kind::type;
    type_id id_{};
    identity::string_name name_{};
  };

  template <typename Builder>
  [[nodiscard]] memory::unique_ptr<item_base> make_item(batch_item_kind kind, type_id id,
                                                        identity::string_name name, Builder&& builder) {
    using item_type = item_model<Builder>;
    auto* raw = memory::make<item_type>(resource_, kind, id, name, std::move(builder));
    memory::unique_ptr<item_base> result{raw};
    result.get_deleter().reset(resource_, [](void* user_data, void* value) noexcept {
      memory::destroy(static_cast<item_type*>(value),
                      static_cast<caors::memory::memory_resource*>(user_data));
    });
    return result;
  }

  [[nodiscard]] static error
  validate_unique_batch_identity(const item_base& item, const containers::vector<type_id>& seen_ids,
                                 const containers::vector<identity::string_name>& seen_names) {
    for (type_id seen_id : seen_ids) {
      if (seen_id == item.id()) {
        return {meta::registration_errc::duplicate_id};
      }
    }

    if (item.name()) {
      for (identity::string_name seen_name : seen_names) {
        if (seen_name == item.name()) {
          return {meta::registration_errc::duplicate_name};
        }
      }
    }

    return {};
  }

  using erased_item_ptr = memory::unique_ptr<item_base>;
  using item_list = containers::vector<erased_item_ptr>;

  meta::registry* registry_ = nullptr;
  memory::memory_resource* resource_ = &memory::default_resource();
  item_list items_{};
  error status_{};
  batch_diagnostic failure_{};
  bool committed_ = false;
};

/** @brief 在指定注册表中创建批量注册器。 */
[[nodiscard]] inline batch_builder batch(meta::registry& registry) noexcept {
  return batch_builder{registry};
}

} // namespace caors::meta::registration
