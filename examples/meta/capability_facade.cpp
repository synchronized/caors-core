// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/cap/intrinsic_traits.h"
#include "caors/meta/cap/sequence.h"
#include "caors/meta/registry_builder.h"
#include "caors/meta/value.h"

#include <iostream>
#include <vector>

int main() {
  std::vector<int> values{1, 2, 3};

  auto registry = caors::meta::registry_builder{}.build();
  if (!registry)
    return 1;
  const auto sequence_type = registry->resolve<std::vector<int>>();
  const auto sequence = sequence_type.capability<caors::meta::cap::sequence>();
  if (!sequence) {
    return 1;
  }

  auto view = sequence.bind<caors::meta::cap::access::read_write>(
      caors::meta::any_ref::from(sequence_type, &values));
  if (!view) {
    return 1;
  }

  std::cout << "size: " << view->size() << '\n';
  for (std::size_t i = 0; i < view->size(); ++i) {
    auto element = view->at(i).try_borrow();
    int* value = element.try_get_mutable<int>();
    if (value == nullptr) {
      return 1;
    }

    *value *= 2;
  }

  for (int value : values) {
    std::cout << value << '\n';
  }

  return 0;
}
