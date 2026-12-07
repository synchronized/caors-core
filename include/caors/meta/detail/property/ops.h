// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/result.h"
#include "caors/meta/value/any.h"

namespace caors::meta {
struct property_write_options;
}

namespace caors::meta::detail {

/** @brief 对象地址已调整到声明类。state 仅供运行时登记的成员指针或全局变量使用。 */
struct property_ops {
  std::optional<any> (*convert)(type expected, const any& source, property_write_options options){};
  type (*owner)(const registry*){};
  type (*value)(const registry*);
  const void* (*borrow_const)(const void* state, const void* object){};
  void* (*borrow_mutable)(const void* state, void* object){};
  result<any> (*read)(const void* state, const void* object, type native,
                      caors::memory::memory_resource*){};
  result<void> (*set_copy)(const void* state, void* object, const void* source){};
  result<void> (*set_move)(const void* state, void* object, void* source){};
};
} // namespace caors::meta::detail
