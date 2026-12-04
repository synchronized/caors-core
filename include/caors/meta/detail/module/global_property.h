// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/detail/property_record.h"
#include "caors/meta/query.h"

#include <string_view>
#include <type_traits>

namespace caors::meta::detail {

template <typename Property> struct global_property_model {
  Property* value = nullptr;
  using value_type = std::remove_cv_t<Property>;

  static bool invoke(void* state, property_request_kind kind, request_payload payload) {
    auto& model = *static_cast<global_property_model*>(state);

    switch (kind) {
    case property_request_kind::owner_type:
      payload.get<property_type_request>().result = {};
      return true;
    case property_request_kind::value_type:
      payload.get<property_type_request>().result = resolve_native_type<value_type>(nullptr);
      return true;
    case property_request_kind::storage_info:
      payload.get<property_storage_info>() = property_storage_info{
          property_storage_kind::global,
          0,
          resolve_native_type<value_type>(payload.get<property_storage_info>().context),
          !std::is_const_v<Property>,
          true,
          !std::is_const_v<Property>,
          false,
      };
      return true;
    case property_request_kind::const_data:
      payload.get<property_const_data_request>().result = model.value;
      return true;
    case property_request_kind::mutable_data:
      if constexpr (std::is_const_v<Property>) {
        payload.get<property_mutable_data_request>().result = nullptr;
      } else {
        payload.get<property_mutable_data_request>().result = model.value;
      }
      return true;
    case property_request_kind::get_any: {
      auto& request = payload.get<property_get_any_request>();
      request.result = model.value != nullptr
                           ? any::copy_from_raw(request.value_type, model.value, request.resource)
                           : any{};
      return true;
    }
    case property_request_kind::set_any: {
      auto& request = payload.get<property_set_any_request>();
      if constexpr (std::is_const_v<Property>) {
        request.result = false;
      } else {
        request.result = request.copy_source_to<Property>(model.value);
      }
      return true;
    }
    }

    return false;
  }
};

template <typename Property>
[[nodiscard]] property_record
make_global_property_record(std::string_view name, Property* pointer,
                            memory::memory_resource* resource = nullptr) {
  using property_type = std::remove_cv_t<Property>;
  if (pointer == nullptr || !resolve_native_type<property_type>(nullptr)) {
    return {};
  }

  using model_type = global_property_model<Property>;
  return property_record{
      string_name{name},
      make_property_wrapper_with_resource<model_type>(resource, model_type{pointer}), resource};
}

} // namespace caors::meta::detail
