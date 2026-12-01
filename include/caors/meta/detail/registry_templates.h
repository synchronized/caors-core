// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_DETAIL_REGISTRY_TEMPLATES_H_
#define CAORS_META_DETAIL_REGISTRY_TEMPLATES_H_

#include "caors/meta/detail/static_type_record_model.h"
#include "caors/meta/error.h"
#include "caors/meta/registry.h"

#include <type_traits>

namespace caors::meta {

template <typename T>
[[nodiscard]] error registry::register_type_for(string_name name, type_guid guid,
                                                type_id parent_id) {
  using value_type = std::remove_cv_t<std::remove_reference_t<T>>;
  const type_id expected_id = detail::static_type_id<value_type>();
  if (!expected_id) {
    return {registration_errc::invalid_type};
  }

  const error status = register_type(expected_id, name, guid, parent_id);
  if (status && status != registration_errc::duplicate_id) {
    return status;
  }

  const error type_info_status = register_cpp_type_info(typeid(value_type), expected_id);
  if (type_info_status) {
    return type_info_status;
  }

  const detail::type_record* fallback = detail::static_type_record_ptr_of<value_type>();
  if (fallback == nullptr || !fallback->valid() || !fallback->value_ops().valid()) {
    return {registration_errc::invalid_type};
  }

  const error static_data_status = ensure_static_type_record(*fallback);
  if (static_data_status) {
    return static_data_status;
  }

  return status;
}

template <typename T> [[nodiscard]] type registry::find_type() const {
  using value_type = std::remove_cv_t<std::remove_reference_t<T>>;
  const type_id id = detail::static_type_id<value_type>();
  return id ? find_type(id) : type{};
}

template <typename Child, typename Parent> [[nodiscard]] error registry::set_type_parent_for() {
  using child_type = std::remove_cv_t<std::remove_reference_t<Child>>;
  using parent_type = std::remove_cv_t<std::remove_reference_t<Parent>>;
  static_assert(std::is_base_of_v<parent_type, child_type>, "Parent must be a base class of Child");

  return set_type_parent(
      detail::static_type_id<child_type>(), detail::static_type_id<parent_type>(),
      detail::parent_cast_ops{
          detail::static_type_id<parent_type>(),
          [](const void* value) noexcept -> const void* {
            return value != nullptr
                       ? static_cast<const parent_type*>(static_cast<const child_type*>(value))
                       : nullptr;
          },
          [](void* value) noexcept -> void* {
            return value != nullptr ? static_cast<parent_type*>(static_cast<child_type*>(value))
                                    : nullptr;
          },
      });
}

} // namespace caors::meta

#endif
