// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include <caors/serialization/codec.h>
#include <caors/serialization/reader.h>
#include <caors/serialization/writer.h>

#ifdef CAORS_META_VALUE_VARIANT_H_
#error "Codec 与流式读写协议不应引入旧 DOM"
#endif

#include <caors/serialization.h>

#if defined(CAORS_OBJECT_H_) || defined(CAORS_OBJECT_SERIALIZATION_H_) ||                          \
    defined(CAORS_OBJECT_MANAGER_H_)
#error "通用序列化入口不能引入旧 Object 管理或引用适配器"
#endif

#include <catch2/catch_all.hpp>

TEST_CASE("headers - serialization reads a value without Object adapters", "[headers]") {
  const auto value = caors::serialization::parse_json("true");
  REQUIRE(value.succeeded());
  CHECK(value->as_bool());
}
