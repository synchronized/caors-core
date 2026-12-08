// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/value/key_step.h"
#include "caors/meta/cap/intrinsic_traits.h"
#include "caors/meta/cap/scalar/contract.h"
#include "caors/meta/detail/type/access.h"

namespace caors::meta {

result<key_step> key_step::copy(const const_any_ref& key) {
  if (!key)
    return unexpected{error{registration_errc::invalid_argument}};
  const auto* native = detail::type_access::native_of(key.get_type());
  if (native && native->borrowed_text) {
    struct text_key {
      containers::string bytes;
      any value;
      explicit text_key(type native, std::string_view input) : bytes(input) {
        const std::string_view view{bytes};
        value = any::copy_from_raw(native, &view);
      }
    };
    auto saved = std::make_shared<text_key>(key.get_type(), native->borrowed_text(key.data()));
    if (!saved->value)
      return unexpected{error{registration_errc::unsupported}};
    return key_step{std::shared_ptr<const any>{saved, &saved->value}};
  }
  const auto* scalar = cap::detail::selected_binding<cap::scalar>(key.get_type());
  if (scalar && scalar->ops.string_borrows_input)
    return unexpected{error{registration_errc::unsupported}};
  auto copy = any::copy_from_raw(key.get_type(), key.data());
  if (!copy)
    return unexpected{error{registration_errc::unsupported}};
  return key_step{std::make_shared<any>(std::move(copy))};
}

} // namespace caors::meta
