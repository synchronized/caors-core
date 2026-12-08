// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/identity/guid.h"
#include "caors/platform/secure_random.h"

#include <array>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
int calls = 0;
int fail_at = 0;
void check(bool ok, const char* diagnostic) {
  if (!ok) {
    std::fprintf(stderr, "%s\n", diagnostic);
    std::abort();
  }
}
} // namespace

extern "C" int __wrap_getentropy(void* output, std::size_t size) {
  ++calls;
  check(size > 0 && size <= 256, "系统调用的缓冲区长度错误");
  if (calls == 1) {
    errno = EINTR;
    return -1;
  }
  if (calls == fail_at) {
    errno = EIO;
    return -1;
  }
  std::memset(output, calls, size);
  return 0;
}

int main() {
  using caors::platform::secure_random;
  check(secure_random({}).has_value() && calls == 0, "空区间触发系统调用");
  std::array<std::byte, 513> out{};
  fail_at = 3;
  auto failed = secure_random(out);
  check(!failed && failed.error() == std::errc::io_error && calls == 3, "部分成功后未传回系统错误");
  check(out.front() == std::byte{2} && out[256] == std::byte{}, "故障未出现在第二段");

  calls = 0;
  fail_at = 0;
  check(secure_random(out).has_value() && calls == 4, "未能重试中断并填满区间");
  for (std::size_t i = 0; i < out.size(); ++i)
    check(out[i] == static_cast<std::byte>(2 + i / 256), "写入区间有缺口或重叠");

  fail_at = calls + 1;
  auto id = caors::guid::v4();
  check(!id && id.error().code() == failed.error(), "UUIDv4 丢失了平台取熵错误");
  check(caors::guid::v4().has_value(), "熵源恢复后仍不能生成标识");
}
