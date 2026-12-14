// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/serialization/data_schema.h"
#include "caors/serialization/types.h"

namespace caors::serialization::detail {
result<void, plan_error> validate_codec_schema(const data_schema&, const caors::value&,
                                               value_format_limits);
} // namespace caors::serialization::detail
