// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/detail/method/method_record.h"
#include "caors/meta/error.h"
#include "caors/meta/registration/method_options.h"

namespace caors::meta::registration::detail {

template <typename M> error apply_method_entry(meta::detail::method_record& method, M&& entry) {
  using entry_type = std::remove_cvref_t<M>;
  if constexpr (std::same_as<entry_type, registration::method_parameter_name_entry>) {
    if (entry.status.failed())
      return entry.status;
    return method.add_parameter_name(entry.name) ? error{}
                                                 : error{registration_errc::invalid_field};
  } else if constexpr (std::same_as<entry_type, registration::method_default_argument_entry>)
    return method.add_default_argument(std::forward<M>(entry).value)
               ? error{}
               : error{registration_errc::invalid_field};
  else
    return method.mutable_metadata().template emplace<M>(std::forward<M>(entry));
}

} // namespace caors::meta::registration::detail
