// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include <caors/serialization/cap/codec.h>
#include <caors/serialization/reader.h>
#include <caors/serialization/writer.h>

#include <caors/serialization.h>

namespace caors::serialization::json {
class field_reader;
}
namespace {
template <typename T> concept complete_type = requires { sizeof(T); };
static_assert(!complete_type<caors::serialization::json::field_reader>,
              "模块总头只需引入逻辑读取接口");
} // namespace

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
