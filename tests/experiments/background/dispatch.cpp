// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "operation.h"
namespace {
// 独立实例严格串行，结果仅在 dispatch 与 release_result 之间有效。
probe::output current;
}
extern "C" unsigned char* dispatch(unsigned op, const unsigned char* data, unsigned size,
                                   unsigned limit, unsigned* length) {
  current = probe::compute(op, {data, size}, limit);
  if (!current.valid(limit))
    return nullptr;
  *length = current.size;
  return current.storage.get();
}
extern "C" void release_result() { current = {}; }
