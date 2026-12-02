// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_SERIALIZATION_DETAIL_POLYMORPHIC_H_
#define CAORS_SERIALIZATION_DETAIL_POLYMORPHIC_H_

#include "caors/result.h"
#include "caors/serialization/types.h"

namespace caors::serialization::detail {

[[nodiscard]] base::string_name polymorphic_type_field(const serialization::context& context);
[[nodiscard]] base::string_name polymorphic_value_field(const serialization::context& context);
[[nodiscard]] base::string_name polymorphic_type_name_field(const serialization::context& context);
[[nodiscard]] bool is_polymorphic_envelope(const core::value& source,
                                           const serialization::context& context) noexcept;
[[nodiscard]] result<type_guid> read_polymorphic_type_guid(const core::value& envelope,
                                                           const serialization::context& context);
[[nodiscard]] const core::value*
read_polymorphic_value(const core::value& envelope, const serialization::context& context) noexcept;
[[nodiscard]] result<meta::type>
resolve_polymorphic_meta_type(const serialization::context& context, type_id declared_base,
                              type_guid dynamic_guid);
[[nodiscard]] value_result make_polymorphic_envelope(type_guid guid, base::string_name type_name,
                                                     core::value stored_value,
                                                     const serialization::context& context);
[[nodiscard]] value_result make_polymorphic_envelope(const meta::type& dynamic_type,
                                                     core::value stored_value,
                                                     const serialization::context& context);

} // namespace caors::serialization::detail

#endif
