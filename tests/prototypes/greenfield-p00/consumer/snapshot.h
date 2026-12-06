// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include <caors/base/memory_resource.h>
#include <caors/base/string_name.h>
#include <caors/base/type_id.h>

struct shared_type {};
struct snapshot {
  const void* resource;
  const void* name;
  std::uint64_t type;
};

namespace {
// 模块各自取样；禁止跨 Runtime 解引用地址或释放对象。
snapshot sample() {
  return {&caors::base::default_resource(), caors::base::string_name{"p00.identity"}.view().data(),
          caors::type_id_of<shared_type>().value()};
}
} // namespace
