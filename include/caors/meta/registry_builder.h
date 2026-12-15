// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/registration/batch.h"

namespace caors::meta {

/** @brief 单线程构建独立的一代类型信息，成功冻结后可跨线程只读共享。 */
class registry_builder final {
public:
  registry_builder() = default;
  /** @brief 自定义资源须覆盖本代注册表和所有待提交候选的寿命。 */
  explicit registry_builder(registry_options options)
      : registry_(std::make_shared<registry>(registry::construction_key{}, options)) {}
  registry_builder(registry_builder&&) noexcept = default;
  registry_builder& operator=(registry_builder&&) noexcept = default;
  registry_builder(const registry_builder&) = delete;
  registry_builder& operator=(const registry_builder&) = delete;

  template <typename T> using type_registration = detail::type_draft<T>;

  /** @brief 在本代资源上收集带有逐项诊断的批量声明。 */
  [[nodiscard]] registration::declaration_batch batch() & {
    return registration::declaration_batch{registry_};
  }

  /** @brief 获取或创建本代模块。同名登记合并，冻结后禁止继续写入。 */
  [[nodiscard]] CAORS_API module_builder module(std::string_view name);

  /** @brief 使用原生声明的持久身份和默认名称。 */
  template <typename T> [[nodiscard]] type_registration<T> type() {
    return type<T>(stable_type_id{});
  }
  /** @brief 仅指定名称，未声明身份的类型只参加运行期登记。 */
  template <typename T> [[nodiscard]] type_registration<T> type(std::string_view name) {
    return type<T>(stable_type_id{}, name);
  }
  /** @brief 指定宿主身份，使用默认名称。非空身份须与已有声明一致。 */
  template <typename T> [[nodiscard]] type_registration<T> type(stable_type_id id) {
    using U = std::remove_cvref_t<T>;
    return type_registration<T>{registry_, id, default_registration_name<U>()};
  }
  /** @brief 指定宿主身份和登记名称。nil 时仍读取原生声明。 */
  template <typename T>
  [[nodiscard]] type_registration<T> type(stable_type_id id, std::string_view name) {
    return type_registration<T>::named(registry_, id, name);
  }
  /** @brief 追加一个独立扩展；可先于正式声明提交，也可只登记原生类型的能力或注解。 */
  template <typename T> [[nodiscard]] auto extend() {
    using U = std::remove_cvref_t<T>;
    if (registry_ && !extensions_)
      extensions_ = std::make_shared<detail::extension_queue>();
    const auto& native = *detail::type_descriptor_of<U>();
    return extension_builder<U>{extensions_, native, default_registration_name<U>(),
                                registry_ ? *registry_->internal_resource()
                                          : caors::default_resource()};
  }
  /** @brief 解析所有扩展并冻结本代。失败返回冲突位置，保留已提交的声明和扩展以供重试。 */
  [[nodiscard]] CAORS_API result<registry_ref, build_diagnostic> build();

private:
  // 仅登记与扩展采用编译器拼写兜底，驻留失败直接传回调用方。
  template <typename T> static result<string_name> default_registration_name() {
    auto name = detail::resolve_native_name<T>({});
    if (name && !*name)
      return string_name::try_intern(caors::compiler_type_name<T>());
    return name;
  }

  std::shared_ptr<registry> registry_ = std::make_shared<registry>(registry::construction_key{});
  std::shared_ptr<detail::extension_queue> extensions_;
};

} // namespace caors::meta
