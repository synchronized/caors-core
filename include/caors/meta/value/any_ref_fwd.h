// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/cap/access.h"

namespace caors::meta {
/** @brief 按访问权限区分的原生借用。 */
template <cap::access A> class basic_any_ref;
using any_ref = basic_any_ref<cap::access::read_write>;
using const_any_ref = basic_any_ref<cap::access::read_only>;
} // namespace caors::meta
