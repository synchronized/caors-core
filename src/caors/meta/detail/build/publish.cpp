// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "../registration/extension_transaction.h"
#include "../registry/registry_state.h"

namespace caors::meta::detail {

build_diagnostic publish_registry(registry_state& state, extension_queue* extensions) {
  extension_transaction transaction{state};
  if (extensions) {
    if (auto diagnostic = transaction.apply(*extensions); diagnostic.cause.failed())
      return diagnostic;
  }
  if (auto diagnostic = validate_registry(state); diagnostic.cause.failed())
    return diagnostic;
  if (auto diagnostic = state.freeze(); diagnostic.cause.failed())
    return diagnostic;
  transaction.commit();
  return {};
}
} // namespace caors::meta::detail
