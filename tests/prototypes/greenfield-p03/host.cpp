// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "../../core/native_identity_boundary/identity.h"

#include <cinttypes>
#include <cstdio>

extern "C" std::uint64_t query_first(bool shared);
extern "C" std::uint64_t query_second(bool shared);

int main() {
  using identity_probe::shared_value;
  const auto shared = caors::type_id_of<shared_value>().value();
  const auto first = query_first(false);
  const auto second = query_second(false);
  std::printf("shared=%" PRIu64 " first_local=%" PRIu64 " second_local=%" PRIu64 "\n", shared,
              first, second);
  // 记录基线对同名局部类型的行为，局部编号相等或不同均不作为通过条件。
  return shared && query_first(true) == shared && query_second(true) == shared && first && second &&
                 first != shared && second != shared && first == query_first(false) &&
                 second == query_second(false) && !caors::type_id_of<void>() &&
                 caors::type_id_of<shared_value*>() != caors::type_id_of<const shared_value*>()
             ? 0
             : 1;
}
