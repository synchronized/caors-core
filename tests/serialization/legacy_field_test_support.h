// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "../../src/caors/serialization/detail/field_operations.h"
#include "caors/meta/query.h"
#include <catch2/catch_all.hpp>

namespace caors::tests::serialization {

// 旧字段后端的回归测试显式选择注册上下文，递归调度仍由库执行。
template <class T>
caors::error write_legacy_fields(const caors::serialization::context& context, const T& object,
                                 caors::serialization::field_writer& writer) {
  const auto type = caors::meta::find<T>(context.effective_type_context());
  REQUIRE(type.registered());
  return caors::serialization::detail::serialize(context, type, &object, writer);
}

template <class T>
caors::error read_legacy_fields(const caors::serialization::context& context, T& object,
                                caors::serialization::field_reader& reader) {
  const auto type = caors::meta::find<T>(context.effective_type_context());
  REQUIRE(type.registered());
  return caors::serialization::detail::deserialize(context, type, &object, reader);
}

} // namespace caors::tests::serialization
