// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/error.h"

namespace caors::meta {

class registry;

/** @brief 向执行回调的注册表登记类型。 */
using registration_fn = error (*)(registry&);

} // namespace caors::meta
