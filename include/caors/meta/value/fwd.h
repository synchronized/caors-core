// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_VALUE_FWD_H_
#define CAORS_META_VALUE_FWD_H_

#include "caors/base/memory_resource.h"
#include "caors/base/string_name.h"
#include "caors/meta/type.h"
#include "caors/base/type_id.h"

#include <cstddef>
#include <iterator>
#include <optional>

namespace caors::meta::detail {
struct pair_storage;
struct tuple_storage;
} // namespace caors::meta::detail

namespace caors::meta {

class any;
class any_ref;
class owned_value;
class value;
class pair_view;
class tuple_view;

} // namespace caors::meta

#endif
