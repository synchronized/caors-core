// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/platform/system_info.h"

#include <cerrno>
#include <sched.h>
#include <unistd.h>

namespace {
bool deny_access = false;
} // namespace

// 在独立进程中模拟受限系统调用和超过固定 cpu_set_t 容量的内核掩码。
extern "C" int sched_getaffinity(pid_t pid, std::size_t bytes, cpu_set_t* mask) noexcept {
  if (deny_access || pid != getpid()) {
    errno = EPERM;
    return -1;
  }
  if (bytes <= sizeof(cpu_set_t)) {
    errno = EINVAL;
    return -1;
  }
  CPU_ZERO_S(bytes, mask);
  CPU_SET_S(0, bytes, mask);
  CPU_SET_S(CPU_SETSIZE, bytes, mask);
  return 0;
}

int main() {
  const auto expanded = caors::platform::available_processor_count();
  if (!expanded || *expanded != 2) {
    return 1;
  }
  deny_access = true;
  const auto denied = caors::platform::available_processor_count();
  return !denied && denied.error() == std::errc::operation_not_permitted ? 0 : 2;
}
