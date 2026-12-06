// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/platform/secure_random.h"
#include "caors/platform/detection.h"

#include <algorithm>

#if CAORS_PLATFORM_WINDOWS
#include <limits>
#include <windows.h>

#include <bcrypt.h>
#elif CAORS_PLATFORM_WEB
#include <emscripten.h>
#elif CAORS_PLATFORM_POSIX
#include <cerrno>
#include <unistd.h>
#endif

namespace caors::platform {

result<void, std::error_code> secure_random(std::span<std::byte> output) noexcept {
  while (!output.empty()) {
#if CAORS_PLATFORM_WINDOWS
    const auto count = (std::min)(output.size(),
                                  static_cast<std::size_t>((std::numeric_limits<ULONG>::max)()));
    if (BCryptGenRandom(nullptr, reinterpret_cast<PUCHAR>(output.data()), static_cast<ULONG>(count),
                        BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0)
      return unexpected{std::make_error_code(std::errc::io_error)};
#elif CAORS_PLATFORM_WEB
    // Web Crypto 限制每次请求 65536 字节；宿主缺少熵源或抛出异常时返回错误。
    const auto count = std::min(output.size(), std::size_t{65536});
    const int status = EM_ASM_INT({
      try {
        if (!globalThis.crypto || typeof globalThis.crypto.getRandomValues !== "function")
          return 1;
        const offset = typeof $0 === "bigint" ? Number($0) : $0 >>> 0;
        globalThis.crypto.getRandomValues(HEAPU8.subarray(offset, offset + Number($1)));
        return 0;
      } catch (e) {
        return 2;
      }
    }, output.data(), count);
    if (status != 0)
      return unexpected{std::make_error_code(status == 1 ? std::errc::not_supported
                                                         : std::errc::io_error)};
#elif CAORS_PLATFORM_POSIX
    // getentropy 每次至多取 256 字节，成功会写满本段。
    const auto count = std::min(output.size(), std::size_t{256});
    if (::getentropy(output.data(), count) != 0) {
      const int code = errno;
      if (code == EINTR)
        continue;
      return unexpected{std::error_code{code, std::generic_category()}};
    }
#else
    return unexpected{std::make_error_code(std::errc::not_supported)};
#endif
#if CAORS_PLATFORM_WINDOWS || CAORS_PLATFORM_WEB || CAORS_PLATFORM_POSIX
    output = output.subspan(count);
#endif
  }
  return {};
}

} // namespace caors::platform
