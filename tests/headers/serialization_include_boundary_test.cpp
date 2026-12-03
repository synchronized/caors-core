// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include <caors/serialization/cap/codec.h>
#include <caors/serialization/reader.h>
#include <caors/serialization/writer.h>

#include <caors/serialization.h>

#if defined(CAORS_OBJECT_H_) || defined(CAORS_OBJECT_SERIALIZATION_H_) ||                          \
    defined(CAORS_OBJECT_MANAGER_H_)
#error "通用序列化入口不能引入旧 Object 管理或引用适配器"
#endif

#include <catch2/catch_all.hpp>

TEST_CASE("headers - serialization reads a value without Object adapters", "[headers]") {
  const auto value = caors::serialization::json::parse("true");
  REQUIRE(value.succeeded());
  REQUIRE(value->get_if<bool>());
  CHECK(*value->get_if<bool>());
}
