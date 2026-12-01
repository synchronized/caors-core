// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "identity.h"

#include "../../../src/caors/base/detail/native_identity_table.h"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <memory_resource>
#include <string>
#include <vector>

namespace {

bool measure(unsigned count) {
  using clock = std::chrono::steady_clock;
  using nanoseconds = std::chrono::duration<double, std::nano>;

  std::vector<std::string> keys;
  std::vector<identity_probe::descriptor> descriptors;
  for (unsigned i = 0; i < count; ++i) {
    const unsigned code = i + 1;
    const std::string name = "caors.identity.fixture." + std::to_string(i);
    keys.emplace_back("A" + std::to_string(name.size()) + ":" + name);
    descriptors.push_back(
        {8, 8, 1, {static_cast<std::uint8_t>(code), static_cast<std::uint8_t>(code >> 8)}});
  }
  caors::base::detail::native_identity_table table{std::pmr::new_delete_resource()};
  const auto start = clock::now();
  for (unsigned i = 0; i < count; ++i) {
    if (table.insert(keys[i], descriptors[i]).id != i + 1)
      return false;
  }
  const auto built = clock::now();
  constexpr unsigned queries = 65536;
  std::uint64_t sum = 0;
  std::uint64_t expected = 0;
  for (unsigned i = 0; i < queries; ++i) {
    const unsigned index = (i * 251U) % count;
    sum += table.insert(keys[index], descriptors[index]).id;
    expected += index + 1;
  }
  const auto done = clock::now();
  if (sum != expected)
    return false;

  std::printf("%u,%.2f,%.2f\n", count, nanoseconds(built - start).count() / count,
              nanoseconds(done - built).count() / queries);
  return true;
}

} // namespace

int main() {
  std::puts("keys,insert_ns_per_key,lookup_ns_per_key");
  for (unsigned size : {64U, 1024U, 8192U}) {
    if (!measure(size))
      return 1;
  }
  return 0;
}
