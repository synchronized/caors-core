// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/export.h"

#include <cstddef>
#include <memory_resource>

namespace caors::memory {

/** @brief CAORS 资源接口，与标准 PMR 是同一类型。资源由调用方管理寿命。 */
using memory_resource = std::pmr::memory_resource;

} // namespace caors::memory
