// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "location_model.h"

namespace caors::meta {

template <bool Mutable> basic_value_ref<Mutable> basic_value_ref<Mutable>::direct(host_ref object) {
  auto native = object.get_type();
  return locate(std::move(native), detail::direct_location<decltype(object)>{std::move(object)});
}

template class basic_value_ref<true>;
template class basic_value_ref<false>;

} // namespace caors::meta
