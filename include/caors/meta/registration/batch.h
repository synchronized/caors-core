// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/config.h"
#include "caors/base/error.h"
#include "caors/containers/string.h"
#include "caors/containers/vector.h"
#include "caors/identity/type_id.h"
#include "caors/identity/type_declaration.h"
#include "caors/memory/default_resource.h"
#include "caors/memory/resource.h"
#include "caors/memory/unique_ptr.h"
#include "caors/meta/error.h"
#include "caors/meta/registration/detail/type_draft.h"
#include "caors/meta/registry.h"

#include <cstddef>
#include <memory>
#include <new>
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
  caors::string_name name{};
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
 * `commit()` 是顺序提交，遇到第一处失败时停止，不回滚之前已经成功暂存的注册项。
 * 需要降低半成功概率时，可先调用 `validate_all()` 做预检；预检不会发布类型记录。
 */
class declaration_batch final {
  class item_base;
  template <typename Builder> class item_model;

  friend class caors::meta::registry_builder;
  explicit declaration_batch(const std::shared_ptr<meta::registry>& target)
      : registry_(target),
        resource_(target ? target->internal_resource() : &caors::default_resource()),
        items_(item_list::allocator_type{resource_}) {}

public:
  declaration_batch(const declaration_batch&) = delete;
  declaration_batch& operator=(const declaration_batch&) = delete;
  declaration_batch(declaration_batch&&) noexcept = default;
  declaration_batch& operator=(declaration_batch&& other) noexcept {
    if (this != &other) {
      // 注册资源与其容器一起转移，保证后续写入使用同一资源。
      std::destroy_at(this);
      std::construct_at(this, std::move(other));
    }
    return *this;
  }

  /** @brief 与单条登记使用相同的草稿。批次跟随本代，移动构建器不影响已创建的批次。 */
  template <typename T> auto& type(std::string_view name) {
    using draft = meta::detail::type_draft<T>;
    auto candidate = draft::named(registry_.lock(), stable_type_id{}, name);
    auto item = make_item<draft>(
        std::is_enum_v<T> ? batch_item_kind::enumeration : batch_item_kind::type, type_id_of<T>(),
        string_name::find(name).value_or(string_name{}), std::move(candidate));
    auto* model = static_cast<item_model<draft>*>(item.get());
    items_.push_back(std::move(item));
    if (status_.ok())
      committed_ = false;
    return model->builder;
  }

  /** @brief 顺序提交注册项，遇到第一处失败时停止。 */
  [[nodiscard]] error commit() {
    if (committed_) {
      return status_;
    }

    failure_ = {};
    status_ = {};
    // 成功项的草稿已经消耗，分配失败后只重试尚未提交的后缀。
    for (; next_ < items_.size(); ++next_) {
      item_base& item = *items_[next_];
#if CAORS_HAS_EXCEPTIONS
      try {
#endif
        status_ = item.commit();
#if CAORS_HAS_EXCEPTIONS
      } catch (const std::bad_alloc&) {
        status_ = caors::errc::out_of_memory;
        failure_ = {item.kind(), next_, item.id(), item.name(), status_};
        throw;
      }
#endif
      if (status_.failed()) {
        failure_ = {item.kind(), next_, item.id(), item.name(), status_};
        break;
      }
    }
    committed_ = true;
    return status_;
  }

  /** @brief 预检剩余项的运行期 ID、名称与非空持久身份冲突，不发布任何记录。 */
  [[nodiscard]] error validate_all() {
    if (committed_) {
      return status_;
    }

    failure_ = {};
    status_ = {};
    for (std::size_t index = next_; index < items_.size(); ++index) {
      item_base& item = *items_[index];
      const error duplicate_status = validate_unique_batch_identity(item, index);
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
  [[nodiscard]] caors::string_name failed_name() const noexcept { return failure_.name; }

  /** @brief 返回首个失败项的可读诊断文本；没有失败时返回空字符串。 */
  [[nodiscard]] caors::string diagnostic_message() const {
    if (!has_diagnostic()) {
      return caors::make_string(resource_);
    }

    caors::string message = caors::make_string(resource_);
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

    [[nodiscard]] virtual stable_type_id stable_id() const noexcept = 0;
    [[nodiscard]] virtual error commit() = 0;
    [[nodiscard]] virtual error validate() = 0;
    [[nodiscard]] virtual batch_item_kind kind() const noexcept = 0;
    [[nodiscard]] virtual type_id id() const noexcept = 0;
    [[nodiscard]] virtual caors::string_name name() const noexcept = 0;
  };

  template <typename Builder> class item_model final : public item_base {
  public:
    item_model(batch_item_kind kind_value, type_id id_value, caors::string_name name_value,
               Builder&& builder_value)
        : builder(std::move(builder_value)), kind_(kind_value), id_(id_value), name_(name_value),
          stable_id_(builder.pending_ ? builder.pending_->stable_id : stable_type_id{}) {}

    [[nodiscard]] stable_type_id stable_id() const noexcept override { return stable_id_; }
    [[nodiscard]] error commit() override { return builder.commit(); }
    [[nodiscard]] error validate() override { return builder.validate(); }
    [[nodiscard]] batch_item_kind kind() const noexcept override { return kind_; }
    [[nodiscard]] type_id id() const noexcept override { return id_; }
    [[nodiscard]] caors::string_name name() const noexcept override { return name_; }

    Builder builder;

  private:
    batch_item_kind kind_ = batch_item_kind::type;
    type_id id_{};
    caors::string_name name_{};
    stable_type_id stable_id_{};
  };

  template <typename Builder>
  [[nodiscard]] caors::unique_ptr<item_base> make_item(batch_item_kind kind, type_id id,
                                                       caors::string_name name, Builder&& builder) {
    using item_type = item_model<Builder>;
    auto* raw = caors::make<item_type>(resource_, kind, id, name, std::move(builder));
    caors::unique_ptr<item_base> result{raw};
    result.get_deleter().reset(resource_, [](void* user_data, void* value) noexcept {
      caors::destroy(static_cast<item_type*>(value),
                     static_cast<caors::memory_resource*>(user_data));
    });
    return result;
  }

  [[nodiscard]] error validate_unique_batch_identity(const item_base& item, std::size_t end) const {
    // 已提交项由注册表查重，批内只需检查此前仍未提交的草稿。
    for (auto i = next_; i < end; ++i) {
      const auto& prior = *items_[i];
      if (prior.id() == item.id())
        return meta::registration_errc::duplicate_id;
      if (item.name() && prior.name() == item.name())
        return meta::registration_errc::duplicate_name;
      if (item.stable_id() && prior.stable_id() == item.stable_id())
        return meta::registration_errc::duplicate_guid;
    }
    return {};
  }

  using erased_item_ptr = caors::unique_ptr<item_base>;
  using item_list = caors::vector<erased_item_ptr>;

  std::weak_ptr<meta::registry> registry_;
  caors::memory_resource* resource_ = &caors::default_resource();
  item_list items_{};
  error status_{};
  batch_diagnostic failure_{};
  std::size_t next_{};
  bool committed_ = false;
};

} // namespace caors::meta::registration
