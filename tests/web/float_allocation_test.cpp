// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/config.h"
#include "caors/meta/detail/call/argument_conversion.h"

#include <array>
#include <cstdlib>
#include <new>
#include <string_view>

#if CAORS_HAS_EXCEPTIONS
namespace {
bool reject_allocations = false;
}

void* operator new(std::size_t bytes) {
  if (!reject_allocations) {
    if (auto* address = std::malloc(bytes ? bytes : 1))
      return address;
  }
  throw std::bad_alloc{};
}

void operator delete(void* address) noexcept { std::free(address); }
void operator delete(void* address, std::size_t) noexcept { std::free(address); }
#endif

int main() {
  namespace meta = caors::meta::detail;
  std::array<char, 160> digits{};
  digits.fill('0');
  digits.back() = '1';
  const std::string_view text{digits.data(), digits.size()};
  long double value = 5;
#if CAORS_HAS_EXCEPTIONS
  // 当前 Web 的 long double 走流后备路径，长文本超过 string 的内联容量。
  if constexpr (!meta::floating_from_chars_supported<long double>) {
    reject_allocations = true;
    try {
      (void)meta::parse_floating_argument(text, value);
    } catch (const std::bad_alloc&) {
      reject_allocations = false;
      return value == 5 ? 0 : 1;
    }
    return 1;
  }
#endif
  return meta::parse_floating_argument(text, value) && value == 1 ? 0 : 1;
}
