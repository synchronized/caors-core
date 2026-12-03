// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_SERIALIZATION_DETAIL_INTERNAL_H_
#define CAORS_SERIALIZATION_DETAIL_INTERNAL_H_

#include "caors/serialization/field_schema.h"
#include "caors/serialization/json_options.h"
#include "caors/serialization/types.h"

namespace caors::serialization::detail {

[[nodiscard]] base::string_name serialized_field_name(const field_schema& field) noexcept;
[[nodiscard]] value_result parse_json_value(std::string_view text, json_options options,
                                            memory::memory_resource* scratch_resource = nullptr);
} // namespace caors::serialization::detail

#endif
