// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

namespace caors::meta::detail {

struct native_type_descriptor;

template <typename T> [[nodiscard]] const native_type_descriptor* native_descriptor_of() noexcept;

} // namespace caors::meta::detail
