// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include CAORS_COMPUTE_HEADER

#include <cstdlib>
#include <emscripten.h>
#include <memory>

namespace {
constexpr auto definition = caors::background::describe_module<CAORS_COMPUTE_MODULE::module>();
}

// 握手清单和分派表来自同一个模块头。
extern "C" const char* caors_manifest() noexcept { return definition.manifest.data(); }

// 在所有者仍存活时复制到独立传输区。捕获 JS 分配异常，先退回 C++ 释放原块。
// clang-format off
EM_JS(int, caors_copy_result, (const void* head, unsigned h, const void* data, unsigned n), {
  try {
    const a = head >>> 0, b = data >>> 0;
    if (a + h > HEAPU8.length || b + n > HEAPU8.length) return 2;
    const bytes = new Uint8Array(h + n);
    if (h) bytes.set(HEAPU8.subarray(a, a + h));
    if (n) bytes.set(HEAPU8.subarray(b, b + n), h);
    Module['caorsResult'] = bytes.buffer;
    return 0;
  } catch (_) {
    return 3;
  }
});
// clang-format on

// 0 成功，1 业务错误，2 无效输出，3 Worker 分配失败。
extern "C" int caors_compute(unsigned id, const std::byte* input, unsigned size, unsigned limit,
                             unsigned* info) {
  using access = caors::background::detail::owned_access;
  for (auto& op : definition.operations) {
    if (op.key.id != id)
      continue;
    if (!size || size > op.max_input || !limit || limit > op.max_output)
      return 2;
    if (op.compute_owned) {
      auto result = op.compute_owned({input, size}, limit);
      if (!result) {
        *info = result.error();
        return 1;
      }
      if (!access::valid(*result, limit))
        return 2;
      const auto head = access::prefix(*result);
      const auto data = access::payload(*result);
      return caors_copy_result(head.data(), head.size(), data.data(), data.size());
    }
    std::unique_ptr<void, decltype(&std::free)> output{std::malloc(limit), &std::free};
    if (!output)
      return 3;
    auto result = op.compute({input, size}, {static_cast<std::byte*>(output.get()), limit});
    if (!result) {
      *info = result.error();
      return 1;
    }
    if (*result > limit)
      return 2;
    return caors_copy_result(nullptr, 0, output.get(), *result);
  }
  return 2;
}
