// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/guid.h"

#include <cerrno>
#include <cstdio>
#include <cstring>

#ifdef P19_WRAP_ENTROPY
namespace {
bool inject_failure = false;
bool partial_write = false;
} // namespace

extern "C" int __real_getentropy(void*, std::size_t);
extern "C" int __wrap_getentropy(void* output, std::size_t size) {
  if (!inject_failure) {
    return __real_getentropy(output, size);
  }
  if (size == 16) {
    std::memset(output, 0xaa, size / 2);
    partial_write = true;
  }
  errno = EIO;
  return -1;
}
#endif

int main() {
  using caors::guid;
  constexpr auto dns = guid::literal("6BA7B810-9DAD-11D1-80B4-00C04FD430C8");
  constexpr guid::byte_array bytes{0x6b, 0xa7, 0xb8, 0x10, 0x9d, 0xad, 0x11, 0xd1,
                                   0x80, 0xb4, 0x00, 0xc0, 0x4f, 0xd4, 0x30, 0xc8};
  static_assert(dns.bytes() == bytes);
  if (dns.string() != "6ba7b810-9dad-11d1-80b4-00c04fd430c8" ||
      guid::v5(dns, "www.example.com") != guid::literal("2ed6657d-e927-568b-95e1-2665a8aea6a2")) {
    std::fputs("GUID 标准向量不符\n", stderr);
    return 1;
  }
#ifdef P19_WRAP_ENTROPY
  inject_failure = true;
  if (guid::v4().has_value() || !partial_write) {
    std::fputs("系统熵部分写入后报错仍交付了 GUID，或故障未触发\n", stderr);
    return 1;
  }
  inject_failure = false;
#endif
  const auto random = guid::v4();
  if (!random || (random->bytes()[6] >> 4) != 4 || (random->bytes()[8] >> 6) != 2) {
    std::fputs("系统熵生成的 UUIDv4 无效\n", stderr);
    return 1;
  }
}
