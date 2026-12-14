// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/serialization/writer.h"

namespace caors::serialization::detail {

error write_logical_value(writer& output, const caors::value& value);

} // namespace caors::serialization::detail
