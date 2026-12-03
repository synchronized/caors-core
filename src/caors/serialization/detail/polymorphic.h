// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_SERIALIZATION_DETAIL_POLYMORPHIC_H_
#define CAORS_SERIALIZATION_DETAIL_POLYMORPHIC_H_

#include "caors/base/type_guid.h"
#include "caors/result.h"
#include "caors/serialization/types.h"

namespace caors::serialization::detail {

[[nodiscard]] base::string_name polymorphic_type_field(const polymorphic_options& options);
[[nodiscard]] base::string_name polymorphic_value_field(const polymorphic_options& options);
[[nodiscard]] bool is_polymorphic_envelope(const core::value& source,
                                           const polymorphic_options& options) noexcept;
[[nodiscard]] result<type_guid> read_polymorphic_type_guid(const core::value& envelope,
                                                           const polymorphic_options& options);
[[nodiscard]] const core::value*
read_polymorphic_value(const core::value& envelope, const polymorphic_options& options) noexcept;
} // namespace caors::serialization::detail

#endif
